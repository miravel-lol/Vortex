// Macro renderer: every game frame advances by exactly 1/fps, is drawn off screen and
// goes to the phone's H.264 encoder. The level's song is added as an AAC track.

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include "macro.hpp"
#include "picture.hpp"
#include "renderer.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#ifdef GEODE_IS_ANDROID
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>
#include <fcntl.h>
#include <unistd.h>
#endif

using namespace geode::prelude;

namespace {
	constexpr int HEIGHTS[] = {480, 720, 1080, 1440, 2160};
	constexpr int SIZES = 5;
	constexpr float TAIL_COMPLETE = 1.5f;  // seconds kept after the end of the level
	constexpr float TAIL_DEATH = 0.7f;     // must end before the game restarts by itself

	std::filesystem::path folder() {
		std::filesystem::path path(Mod::get()->getSaveDir().string());
		path /= "renders";
		std::error_code ec;
		std::filesystem::create_directories(path, ec);
		return path;
	}

	bool s_pending = false;
	bool s_completed = false;
}

#ifdef GEODE_IS_ANDROID

namespace {
	constexpr int64_t WAIT_US = 10000;
	constexpr int WAIT_TRIES = 500;  // 5 seconds without progress is a dead encoder
	constexpr int COLOR_NV12 = 21;   // YUV420 semi-planar

	struct Packet {
		std::vector<uint8_t> data;
		AMediaCodecBufferInfo info;
	};

	// one encoder and the track it feeds
	struct Stream {
		AMediaCodec* codec = nullptr;
		int track = -1;
		AMediaFormat* format = nullptr;  // known after the first output
		std::deque<Packet> waiting;      // encoded before the file was opened
		bool ended = false;

		void close() {
			if (codec) {
				AMediaCodec_stop(codec);
				AMediaCodec_delete(codec);
				codec = nullptr;
			}
			if (format) {
				AMediaFormat_delete(format);
				format = nullptr;
			}
		}
	};

	// While a video is made, the game lays everything out for a 16:9 screen, like a
	// computer monitor. The phone shows it stretched until the old shape is back.
	struct MonitorShape {
		bool active = false;
		CCSize design;
		CCSize winSize;
		CCRect viewport;
		float scaleX = 1.f;
		float scaleY = 1.f;

		void apply() {
			auto view = CCEGLView::get();
			auto director = CCDirector::get();
			design = view->m_obDesignResolutionSize;
			winSize = director->m_obWinSizeInPoints;
			viewport = view->m_obViewPortRect;
			scaleX = view->m_fScaleX;
			scaleY = view->m_fScaleY;
			active = true;

			auto screen = view->m_obScreenSize;
			CCSize shape(std::round(design.height * 16.f / 9.f), design.height);
			view->m_obDesignResolutionSize = shape;
			director->m_obWinSizeInPoints = shape;
			view->m_obViewPortRect = CCRect(0.f, 0.f, screen.width, screen.height);
			view->m_fScaleX = screen.width / shape.width;
			view->m_fScaleY = screen.height / shape.height;
			director->setProjection(director->getProjection());
		}

		// drawing and clipping inside the off-screen picture use the picture's own pixels
		void intoPicture(bool inside, int width = 0, int height = 0) {
			auto view = CCEGLView::get();
			auto shape = view->m_obDesignResolutionSize;
			auto screen = view->m_obScreenSize;
			view->m_fScaleX = (inside ? width : screen.width) / shape.width;
			view->m_fScaleY = (inside ? height : screen.height) / shape.height;
			view->m_obViewPortRect = inside
				? CCRect(0.f, 0.f, width, height)
				: CCRect(0.f, 0.f, screen.width, screen.height);
		}

		void restore() {
			if (!active) return;
			active = false;
			auto view = CCEGLView::get();
			auto director = CCDirector::get();
			view->m_obDesignResolutionSize = design;
			director->m_obWinSizeInPoints = winSize;
			view->m_obViewPortRect = viewport;
			view->m_fScaleX = scaleX;
			view->m_fScaleY = scaleY;
			director->setProjection(director->getProjection());
		}
	};

	// shader effects draw through a picture of the screen's size
	void remakeShaders(PlayLayer* level) {
		if (level && level->m_shaderLayer) level->m_shaderLayer->setupShader(true);
	}

	struct Session {
		MonitorShape screen;
		Stream video;
		Stream audio;
		AMediaMuxer* muxer = nullptr;
		int file = -1;
		bool started = false;
		std::string path;

		int width = 0;
		int height = 0;
		int scale = 2;  // drawn this many times larger and then averaged down
		int fps = 60;
		int64_t frames = 0;
		float tail = -1.f;  // counts down once the level is over

		std::vector<int16_t> song;  // stereo
		int rate = 44100;
		size_t songStart = 0;       // first sample pair of the video
		int64_t samples = 0;        // sample pairs sent to the encoder

		Ref<CCRenderTexture> texture;
		std::vector<uint8_t> pixels;
		std::vector<uint8_t> nv12;
		Ref<CCLabelBMFont> label;

		~Session() {
			screen.restore();
			video.close();
			audio.close();
			if (muxer) AMediaMuxer_delete(muxer);
			if (file >= 0) ::close(file);
		}
	};

	std::unique_ptr<Session> s_session;

	// ----- encoders and the file -----

	AMediaCodec* makeEncoder(char const* mime, AMediaFormat* format) {
		auto codec = AMediaCodec_createEncoderByType(mime);
		bool ok = codec &&
			AMediaCodec_configure(codec, format, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK &&
			AMediaCodec_start(codec) == AMEDIA_OK;
		AMediaFormat_delete(format);
		if (!ok && codec) {
			AMediaCodec_delete(codec);
			codec = nullptr;
		}
		return codec;
	}

	// asks for the best first, then for less when the phone refuses
	AMediaCodec* makeVideoEncoder(int width, int height, int fps) {
		for (int attempt = 0; attempt < 3; attempt++) {
			auto format = AMediaFormat_new();
			AMediaFormat_setString(format, "mime", "video/avc");
			AMediaFormat_setInt32(format, "width", width);
			AMediaFormat_setInt32(format, "height", height);
			AMediaFormat_setInt32(format, "color-format", COLOR_NV12);
			// 35 and 60 Mbps are plenty for 2K and 4K
			int most = height > 1440 ? 60'000'000 : height > 1080 ? 35'000'000 : 50'000'000;
			int bitrate = std::min(width * height * fps / 4, most);
			AMediaFormat_setInt32(format, "bitrate", attempt < 2 ? bitrate : bitrate / 3 * 2);
			AMediaFormat_setInt32(format, "frame-rate", fps);
			AMediaFormat_setInt32(format, "i-frame-interval", 1);
			// BT.709, limited range
			AMediaFormat_setInt32(format, "color-standard", 1);
			AMediaFormat_setInt32(format, "color-range", 2);
			AMediaFormat_setInt32(format, "color-transfer", 3);
			if (attempt == 0) {
				AMediaFormat_setInt32(format, "profile", 8);     // High
				// level 4.2 goes up to 1080p60, level 5.2 up to 4K60
				AMediaFormat_setInt32(format, "level", height > 1080 ? 0x10000 : 0x2000);
			}
			if (auto codec = makeEncoder("video/avc", format)) return codec;
		}
		return nullptr;
	}

	void write(Session& s, Stream& stream, uint8_t const* data, AMediaCodecBufferInfo const& info) {
		if (stream.track >= 0) AMediaMuxer_writeSampleData(s.muxer, stream.track, data, &info);
	}

	// the file starts once every encoder has told its format
	void startFile(Session& s) {
		if (s.started || !s.video.format) return;
		if (s.audio.codec && !s.audio.format) return;
		s.video.track = static_cast<int>(AMediaMuxer_addTrack(s.muxer, s.video.format));
		if (s.audio.codec) s.audio.track = static_cast<int>(AMediaMuxer_addTrack(s.muxer, s.audio.format));
		if (AMediaMuxer_start(s.muxer) != AMEDIA_OK) return;
		s.started = true;
		for (auto stream : {&s.video, &s.audio}) {
			for (auto& packet : stream->waiting) write(s, *stream, packet.data.data(), packet.info);
			stream->waiting.clear();
		}
	}

	// takes everything the encoder has ready; true when something came out
	bool drain(Session& s, Stream& stream, int64_t wait) {
		bool any = false;
		while (stream.codec && !stream.ended) {
			AMediaCodecBufferInfo info;
			auto index = AMediaCodec_dequeueOutputBuffer(stream.codec, &info, wait);
			if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
				if (stream.format) AMediaFormat_delete(stream.format);
				stream.format = AMediaCodec_getOutputFormat(stream.codec);
				startFile(s);
				continue;
			}
			if (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
			if (index < 0) break;

			size_t capacity = 0;
			auto buffer = AMediaCodec_getOutputBuffer(stream.codec, index, &capacity);
			// the codec settings are already part of the format
			if (buffer && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
				if (s.started) {
					write(s, stream, buffer, info);
				} else {
					Packet packet;
					packet.data.assign(buffer, buffer + info.offset + info.size);
					packet.info = info;
					stream.waiting.push_back(std::move(packet));
				}
			}
			if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) stream.ended = true;
			AMediaCodec_releaseOutputBuffer(stream.codec, index, false);
			any = true;
		}
		return any;
	}

	// copies one block into the encoder; an empty block with "end" closes the stream
	bool feed(Session& s, Stream& stream, uint8_t const* data, size_t size, int64_t timeUs, bool end) {
		for (int i = 0; i < WAIT_TRIES; i++) {
			auto index = AMediaCodec_dequeueInputBuffer(stream.codec, WAIT_US);
			if (index < 0) {
				drain(s, stream, 0);
				continue;
			}
			size_t capacity = 0;
			auto buffer = AMediaCodec_getInputBuffer(stream.codec, index, &capacity);
			if (!buffer || capacity < size) return false;
			if (size) std::memcpy(buffer, data, size);
			AMediaCodec_queueInputBuffer(
				stream.codec, index, 0, size, timeUs, end ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0
			);
			return true;
		}
		return false;
	}

	// ----- sound -----

	bool feedAudioUntil(Session& s, int64_t pairs) {
		if (!s.audio.codec) return true;
		int16_t block[1024 * 2];
		while (s.samples < pairs) {
			for (size_t i = 0; i < 1024; i++) {
				size_t at = s.songStart + static_cast<size_t>(s.samples) + i;
				bool inside = at * 2 + 1 < s.song.size();
				block[i * 2] = inside ? s.song[at * 2] : 0;
				block[i * 2 + 1] = inside ? s.song[at * 2 + 1] : 0;
			}
			int64_t timeUs = s.samples * 1000000 / s.rate;
			if (!feed(s, s.audio, reinterpret_cast<uint8_t const*>(block), sizeof(block), timeUs, false)) return false;
			s.samples += 1024;
			drain(s, s.audio, 0);
		}
		return true;
	}

	std::string songPath(PlayLayer* level) {
		auto info = level->m_level;
		std::string path;
		if (info->m_songID > 0) {
			path = MusicDownloadManager::sharedState()->pathForSong(info->m_songID);
		} else {
			std::string name = LevelTools::getAudioFileName(info->m_audioTrack);
			path = CCFileUtils::get()->fullPathForFilename(name.c_str(), false);
		}
		// files inside the game package need their own address
		if (path.starts_with("assets/")) path = "file:///android_asset/" + path.substr(7);
		return path;
	}

	// decodes the whole song to 16-bit stereo
	bool loadSong(Session& s, std::string const& path) {
		auto system = FMODAudioEngine::sharedEngine()->m_system;
		FMOD::Sound* sound = nullptr;
		if (system->createSound(path.c_str(), FMOD_OPENONLY | FMOD_ACCURATETIME, nullptr, &sound) != FMOD_OK) {
			return false;
		}
		FMOD_SOUND_FORMAT format = FMOD_SOUND_FORMAT_NONE;
		int channels = 0;
		int bits = 0;
		float rate = 0.f;
		sound->getFormat(nullptr, &format, &channels, &bits);
		sound->getDefaults(&rate, nullptr);

		bool isFloat = format == FMOD_SOUND_FORMAT_PCMFLOAT;
		bool is16 = format == FMOD_SOUND_FORMAT_PCM16;
		if ((!isFloat && !is16) || channels < 1 || rate < 8000.f) {
			sound->release();
			return false;
		}
		s.rate = static_cast<int>(rate);

		size_t step = static_cast<size_t>(channels) * (isFloat ? 4 : 2);
		std::vector<uint8_t> chunk(step * 4096);
		// 20 minutes at most
		while (s.song.size() < static_cast<size_t>(s.rate) * 2 * 1200) {
			unsigned int got = 0;
			auto result = sound->readData(chunk.data(), static_cast<unsigned int>(chunk.size()), &got);
			for (size_t at = 0; at + step <= got; at += step) {
				for (int side = 0; side < 2; side++) {
					size_t channel = static_cast<size_t>(std::min(side, channels - 1));
					int16_t value = 0;
					if (isFloat) {
						float f = 0.f;
						std::memcpy(&f, chunk.data() + at + channel * 4, 4);
						value = static_cast<int16_t>(std::clamp(f, -1.f, 1.f) * 32767.f);
					} else {
						std::memcpy(&value, chunk.data() + at + channel * 2, 2);
					}
					s.song.push_back(value);
				}
			}
			if (result != FMOD_OK || got == 0) break;
		}
		sound->release();
		return !s.song.empty();
	}

	void muteGame(bool mute) {
		FMOD::ChannelGroup* master = nullptr;
		FMODAudioEngine::sharedEngine()->m_system->getMasterChannelGroup(&master);
		if (master) master->setMute(mute);
	}

	// ----- picture -----

	// the level is drawn right at the size of the video, not at the size of the phone's
	bool grab(Session& s, PlayLayer* level) {
		int w = s.width * s.scale;
		int h = s.height * s.scale;
		s.pixels.resize(static_cast<size_t>(w) * h * 4);

		// the buttons and the progress bar stay out of the video
		CCNode* hidden[] = {level->m_uiLayer, level->m_progressBar, level->m_percentageLabel};
		bool shown[3] = {};
		for (int i = 0; i < 3; i++) {
			if (!hidden[i]) continue;
			shown[i] = hidden[i]->isVisible();
			hidden[i]->setVisible(false);
		}

		s.screen.intoPicture(true, w, h);
		s.texture->beginWithClear(0.f, 0.f, 0.f, 1.f);
		// the buffer has its own size: take the game's usual view of the level and let it fill the buffer
		auto director = CCDirector::get();
		director->setProjection(director->getProjection());
		glViewport(0, 0, w, h);
		level->visit();
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, s.pixels.data());
		s.texture->end();
		s.screen.intoPicture(false);

		for (int i = 0; i < 3; i++) {
			if (hidden[i]) hidden[i]->setVisible(shown[i]);
		}

		picture::toNV12(s.pixels.data(), s.width, s.height, s.scale, s.nv12.data());
		return feed(s, s.video, s.nv12.data(), s.nv12.size(), s.frames * 1000000 / s.fps, false);
	}

	// ----- start and stop -----

	std::string begin(PlayLayer* level) {
		auto s = std::make_unique<Session>();
		s->fps = renderer::fps();
		s->height = renderer::height();
		s->width = s->height * 16 / 9 & ~15;

		std::string name = macro::exportName();
		if (name.ends_with(".gdr")) name.resize(name.size() - 4);
		std::filesystem::path path;
		std::error_code ec;
		for (int i = 1;; i++) {
			path = folder() / fmt::format("{}_{}.mp4", name, i);
			if (!std::filesystem::exists(path, ec)) break;
		}
		s->path = path.string();

		s->video.codec = makeVideoEncoder(s->width, s->height, s->fps);
		if (!s->video.codec) {
			return s->height > 1080
				? fmt::format("This phone cannot encode {}p at {} FPS. Try 30 FPS or a smaller size", s->height, s->fps)
				: std::string("The phone could not start the video encoder");
		}
		s->nv12.resize(static_cast<size_t>(s->width) * s->height * 3 / 2);

		std::string warning;
		if (renderer::sound()) {
			if (loadSong(*s, songPath(level))) {
				auto audio = AMediaFormat_new();
				AMediaFormat_setString(audio, "mime", "audio/mp4a-latm");
				AMediaFormat_setInt32(audio, "sample-rate", s->rate);
				AMediaFormat_setInt32(audio, "channel-count", 2);
				AMediaFormat_setInt32(audio, "bitrate", 192000);
				AMediaFormat_setInt32(audio, "aac-profile", 2);
				AMediaFormat_setInt32(audio, "max-input-size", 8192);
				s->audio.codec = makeEncoder("audio/mp4a-latm", audio);
				float offset = level->m_levelSettings ? level->m_levelSettings->m_songOffset : 0.f;
				s->songStart = static_cast<size_t>(std::max(0.f, offset) * s->rate);
			}
			if (!s->audio.codec) warning = "No song found, rendering without sound";
		}

		s->file = ::open(s->path.c_str(), O_CREAT | O_TRUNC | O_RDWR, 0644);
		if (s->file >= 0) s->muxer = AMediaMuxer_new(s->file, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);
		if (!s->muxer) return "Could not create the video file";

		s->screen.apply();
		remakeShaders(level);
		auto size = CCDirector::get()->getWinSize();
		GLint limit = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
		// 2K and 4K are sharp enough as they are, twice as large would take too long
		if (s->height > 1080 || s->width * s->scale > limit) s->scale = 1;
		float factor = CCDirector::get()->getContentScaleFactor();
		s->texture = CCRenderTexture::create(
			static_cast<int>(std::ceil(s->width * s->scale / factor)),
			static_cast<int>(std::ceil(s->height * s->scale / factor)),
			kCCTexture2DPixelFormat_RGBA8888, GL_DEPTH24_STENCIL8_OES
		);
		if (!s->texture) {
			s.reset();
			remakeShaders(level);
			return "Could not create the picture buffer";
		}

		// the label is on the scene, so it is not part of the video
		auto label = CCLabelBMFont::create("Rendering...", "bigFont.fnt");
		label->setScale(0.35f);
		label->setPosition(ccp(size.width / 2.f, 10.f));
		if (auto scene = CCDirector::get()->getRunningScene()) scene->addChild(label, 500);
		s->label = label;

		if (!macro::setPlaying(true)) {
			label->removeFromParent();
			s.reset();
			remakeShaders(level);
			return "Record or load a macro first";
		}
		if (!warning.empty()) Notification::create(warning, NotificationIcon::Warning)->show();

		muteGame(true);
		s_completed = false;
		s_session = std::move(s);
		level->resetLevelFromStart();
		return "";
	}

	void finish() {
		if (!s_session) return;
		auto s = std::move(s_session);
		muteGame(false);
		macro::setPlaying(false);
		if (s->label) s->label->removeFromParent();

		feedAudioUntil(*s, s->frames * s->rate / s->fps);
		for (auto stream : {&s->video, &s->audio}) {
			if (!stream->codec) continue;
			feed(*s, *stream, nullptr, 0, s->frames * 1000000 / s->fps, true);
		}
		for (int i = 0; i < WAIT_TRIES; i++) {
			drain(*s, s->video, WAIT_US);
			drain(*s, s->audio, WAIT_US);
			if (s->video.ended && (!s->audio.codec || s->audio.ended)) break;
		}
		bool ok = s->started && s->frames > 0 && AMediaMuxer_stop(s->muxer) == AMEDIA_OK;
		std::string path = s->path;
		s.reset();
		// the old screen shape is back now
		remakeShaders(PlayLayer::get());

		if (ok) {
			Mod::get()->setSavedValue<std::string>("last-video", path);
			Notification::create("Video ready: Macro, Export, Save video", NotificationIcon::Success, 4.f)->show();
		} else {
			std::error_code ec;
			std::filesystem::remove(path, ec);
			Notification::create("The video could not be written", NotificationIcon::Error, 4.f)->show();
		}
	}
}

#endif

// ---------------------------------------------------------------

namespace renderer {
	bool available() {
#ifdef GEODE_IS_ANDROID
		return true;
#else
		return false;
#endif
	}

	bool isRendering() {
#ifdef GEODE_IS_ANDROID
		return s_pending || s_session != nullptr;
#else
		return false;
#endif
	}

	int height() {
		int i = Mod::get()->getSavedValue<int>("video-height", 1);
		return HEIGHTS[i >= 0 && i < SIZES ? i : 1];
	}

	void cycleHeight() {
		int i = Mod::get()->getSavedValue<int>("video-height", 1);
		Mod::get()->setSavedValue<int>("video-height", (i + 1) % SIZES);
	}

	int fps() {
		return Mod::get()->getSavedValue<bool>("video-30", false) ? 30 : 60;
	}

	void cycleFps() {
		Mod::get()->setSavedValue<bool>("video-30", !Mod::get()->getSavedValue<bool>("video-30", false));
	}

	bool sound() {
		return !Mod::get()->getSavedValue<bool>("video-mute", false);
	}

	void toggleSound() {
		Mod::get()->setSavedValue<bool>("video-mute", sound());
	}

	std::string request() {
		if (!available()) return "Video rendering works on Android only";
		auto level = PlayLayer::get();
		if (!level) return "Open a level, pause and start the render there";
		if (level->m_isPracticeMode) return "Leave practice mode first";
		if (!macro::hasInputs()) return "Record or load a macro first";
		s_pending = true;
		return "";
	}

	float beforeFrame() {
#ifdef GEODE_IS_ANDROID
		auto level = PlayLayer::get();
		if (s_pending && level && !level->m_isPaused) {
			s_pending = false;
			auto error = begin(level);
			if (!error.empty()) Notification::create(error, NotificationIcon::Error, 4.f)->show();
		}
		if (!s_session) return 0.f;
		// pausing or leaving the level ends the video
		if (!level || level->m_isPaused) {
			finish();
			return 0.f;
		}
		return 1.f / static_cast<float>(s_session->fps);
#else
		return 0.f;
#endif
	}

	void afterFrame() {
#ifdef GEODE_IS_ANDROID
		auto level = PlayLayer::get();
		if (!s_session || !level) return;
		auto& s = *s_session;

		bool ok = grab(s, level);
		if (ok) {
			s.frames++;
			drain(s, s.video, 0);
			ok = feedAudioUntil(s, s.frames * s.rate / s.fps);
		}
		if (s.label) {
			s.label->setString(fmt::format("Rendering {}%, pause to stop", level->getCurrentPercentInt()).c_str());
		}

		bool dead = level->m_player1 && level->m_player1->m_isDead;
		if (s.tail < 0.f && (s_completed || dead)) s.tail = s_completed ? TAIL_COMPLETE : TAIL_DEATH;
		if (s.tail >= 0.f) {
			s.tail -= 1.f / s.fps;
			if (s.tail < 0.f) ok = false;
		}

		if (!ok) {
			bool completed = s_completed;
			finish();
			// safe mode kept the finished level on screen, restart it now
			if (completed) level->resetLevel();
		}
#endif
	}

	bool holdCompletion() {
#ifdef GEODE_IS_ANDROID
		if (!s_session) return false;
		s_completed = true;
		return true;
#else
		return false;
#endif
	}

	std::string lastVideo() {
		std::string path = Mod::get()->getSavedValue<std::string>("last-video", "");
		std::error_code ec;
		if (path.empty() || !std::filesystem::exists(std::filesystem::path(path), ec)) return "";
		return path;
	}
}

#ifdef GEODE_IS_ANDROID
class $modify(RendererPlayLayer, PlayLayer) {
	// the pause screen must be built for the phone's own shape
	void pauseGame(bool unfocused) {
		finish();
		PlayLayer::pauseGame(unfocused);
	}

	void onQuit() {
		s_pending = false;
		finish();
		PlayLayer::onQuit();
	}
};
#endif
