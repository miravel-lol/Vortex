#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayerObject.hpp>

// Everything about a player that decides how it moves. Used by the macro bot (practice
// checkpoints) and by the trajectory (to copy the player into its invisible twin).

#define VORTEX_PLAYER_FIELDS(X) \
	X(m_wasTeleported) X(m_fixGravityBug) X(m_reverseSync) X(m_yVelocityBeforeSlope) X(m_dashX) \
	X(m_dashY) X(m_dashAngle) X(m_dashStartTime) X(m_dashRing) X(m_slopeStartTime) \
	X(m_maybeLastGroundObject) X(m_lastCollisionBottom) X(m_lastCollisionTop) \
	X(m_lastCollisionLeft) X(m_lastCollisionRight) X(m_prevCollisionBottom) X(m_prevCollisionTop) \
	X(m_currentSlope2) X(m_preLastGroundObject) X(m_slopeAngle) X(m_slopeSlidingMaybeRotated) \
	X(m_collidedObject) X(m_lastGroundObject) X(m_collidingWithLeft) X(m_collidingWithRight) \
	X(m_scaleXRelated2) X(m_groundYVelocity) X(m_yVelocityRelated) X(m_scaleXRelated3) \
	X(m_collidingBetweenSteps) X(m_scaleXRelated4) X(m_scaleXRelated5) X(m_isCollidingWithSlope) \
	X(m_isBallRotating) X(m_noPotentialSlope) X(m_currentPotentialSlope) X(m_currentSlope) \
	X(m_slopeCenterOffset) X(m_collidingWithSlopeId) X(m_slopeIsDownhill) X(m_slopeAngleRadians) \
	X(m_rotationSpeed) X(m_rotateSpeed) X(m_isRotating) X(m_ballSpinning) X(m_speedMultiplier) \
	X(m_yStart) X(m_gravity) X(m_gameModeChangedTime) X(m_ringJumpedSincePress) \
	X(m_hasStartedFalling) X(m_landedSinceFlip) X(m_lastJumpTime) X(m_lastFlipTime) \
	X(m_lastSpiderFlipTime) X(m_accelerationOrSpeed) X(m_snapDistance) X(m_usedRingThisStep) \
	X(m_objectSnappedTo) X(m_specialGroundHit) X(m_slopeRotation) X(m_currentSlopeYVelocity) \
	X(m_lastSlopeSnapY) X(m_lastSlopeSnapOffset) X(m_lastSlopeSnapAtFarEdge) \
	X(m_lastSlopeSnapAtNearEdge) X(m_isAccelerating) X(m_isCurrentSlopeTop) X(m_collidedTopMinY) \
	X(m_collidedBottomMaxY) X(m_collidedLeftMaxX) X(m_collidedRightMinX) X(m_maybeIsColliding) \
	X(m_jumpBuffered) X(m_stateRingJump) X(m_wasJumpBuffered) X(m_wasRobotJump) \
	X(m_stateJumpBuffered) X(m_statePreJump) X(m_touchedRing) X(m_touchedCustomRing) \
	X(m_touchedGravityPortal) X(m_brokeBlockSincePress) X(m_touchedPad) X(m_yVelocity) \
	X(m_fallSpeed) X(m_isOnSlope) X(m_wasOnSlope) X(m_slopeVelocity) X(m_slopeResnapped) \
	X(m_isShip) X(m_isBird) X(m_isBall) X(m_isDart) X(m_isRobot) X(m_isSpider) X(m_isUpsideDown) \
	X(m_isOnGround) X(m_isGoingLeft) X(m_isSideways) X(m_isSwing) X(m_reverseCooldown) \
	X(m_maybeReverseSpeed) X(m_reverseSyncStep) X(m_ballRollSpeed) X(m_isDashing) \
	X(m_dashFireFrame) X(m_groundObjectMaterial) X(m_vehicleSize) X(m_playerSpeed) \
	X(m_lastPlayerPos) X(m_lastPortalPos) X(m_lastRotation) X(m_touchingGround) X(m_lastLandTime) \
	X(m_decelerationRamp) X(m_isRising) X(m_lastGroundXDeltaTime) X(m_decreaseBoostSlide) \
	X(m_isLocked) X(m_controlsDisabled) X(m_lastGroundedPos) X(m_lastActivatedPortal) \
	X(m_position) X(m_totalTime) X(m_diagonalYStep) X(m_followRelated) X(m_followSampleTimer) \
	X(m_stateOnGround) X(m_stateBoostY) X(m_stateBoostX) X(m_stateNoWallPush) X(m_stateScale) \
	X(m_platformerXVelocity) X(m_holdingRight) X(m_holdingLeft) X(m_leftPressedFirst) \
	X(m_platformXMove) X(m_hasPlatformMomentum) X(m_platformMomentum) X(m_forcedSlopeSlide) \
	X(m_isSliding) X(m_slopeSpeedBonus) X(m_isOnIce) X(m_platformRideTime) X(m_wasTouchingGround) \
	X(m_wasCollidingTopOrBottom) X(m_slopeJumpCount) X(m_slopeJumpResetTime) \
	X(m_changedDirectionsTime) X(m_slopeEndTime) X(m_isMoving) X(m_forcedSlideLeft) \
	X(m_forcedSlideRight) X(m_lastSlideLeft) X(m_slideSlopeAngle) X(m_isPlatformer) \
	X(m_stateNoAutoJump) X(m_stateDartSlide) X(m_stateHitHead) X(m_stateFlipGravity) \
	X(m_gravityMod) X(m_stateForce) X(m_stateForceVector) X(m_affectedByForces) X(m_lastMovedTime) \
	X(m_playerSpeedAC) X(m_fixRobotJump) X(m_inputsLocked) X(m_isOutOfBounds) X(m_fallStartY)

namespace vortex {
	struct PlayerState {
#define VORTEX_DECLARE(name) decltype(PlayerObject::name) name{};
		VORTEX_PLAYER_FIELDS(VORTEX_DECLARE)
#undef VORTEX_DECLARE
		decltype(PlayerObject::m_holdingButtons) holding;
		cocos2d::CCPoint nodePosition;
		float nodeRotation = 0.f;
	};

	inline void saveState(PlayerState& out, PlayerObject* player) {
#define VORTEX_SAVE(name) out.name = player->name;
		VORTEX_PLAYER_FIELDS(VORTEX_SAVE)
#undef VORTEX_SAVE
		out.holding = player->m_holdingButtons;
		out.nodePosition = player->getPosition();
		out.nodeRotation = player->getRotation();
	}

	inline void loadState(PlayerObject* player, PlayerState const& in) {
		player->setPosition(in.nodePosition);
		player->setRotation(in.nodeRotation);
#define VORTEX_LOAD(name) player->name = in.name;
		VORTEX_PLAYER_FIELDS(VORTEX_LOAD)
#undef VORTEX_LOAD
		player->m_holdingButtons = in.holding;
	}
}
