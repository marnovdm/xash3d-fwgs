/*
vr_usercmd_sidecar.h - ABI-neutral VR usercmd extension
*/
#ifndef VR_USERCMD_SIDECAR_H
#define VR_USERCMD_SIDECAR_H

#include <float.h>
#include <stdint.h>
#include <string.h>

#define VR_USERCMD_SIDECAR_VERSION 2u
/* Version 1 (35-byte records, no off-hand velocity, no climb flags) is still accepted on the wire and
 * served to game DLLs that do not export VR_UsercmdSidecarVersion. */
#define VR_USERCMD_SIDECAR_VERSION_MIN 1u

#define VR_USERCMD_SIDECAR_LADDER_VALID ( 1u << 0 )
#define VR_USERCMD_SIDECAR_POSE_VALID   ( 1u << 1 )
/* the weapon / off hand holds a ladder: grip pressed with the hand on it, held since (decided by the
 * client DLL, which keeps that state; player movement only follows the hands' velocities) */
#define VR_USERCMD_SIDECAR_CLIMB_WEAPON  ( 1u << 2 )
#define VR_USERCMD_SIDECAR_CLIMB_OFFHAND ( 1u << 3 )
#define VR_USERCMD_SIDECAR_CLIMB ( VR_USERCMD_SIDECAR_CLIMB_WEAPON | VR_USERCMD_SIDECAR_CLIMB_OFFHAND )
/* no stock ladder hold this move (the body clings to a ladder while inside it): hands-only climbing
 * (vr_hand_ladders 2), or the hands have let go of a ladder
 * and the movement stick has not been used since, no hand grabbed again and the player has not landed
 * (decided by the client DLL) */
#define VR_USERCMD_SIDECAR_NO_LADDER_HOLD ( 1u << 4 )
/* flags the client DLL owns, passed through by the engine */
#define VR_USERCMD_SIDECAR_GAME_FLAGS ( VR_USERCMD_SIDECAR_CLIMB | VR_USERCMD_SIDECAR_NO_LADDER_HOLD )
#define VR_USERCMD_SIDECAR_WIRE_BYTES 41u
#define VR_USERCMD_SIDECAR_V1_WIRE_BYTES 35u

#ifdef _WIN32
#define VR_USERCMD_SIDECAR_EXPORT __declspec( dllexport )
#define VR_USERCMD_SIDECAR_CALL __cdecl
#else
#define VR_USERCMD_SIDECAR_EXPORT __attribute__((visibility("default")))
#define VR_USERCMD_SIDECAR_CALL
#endif

/* This record is never embedded in usercmd_t or playermove_t.  Position
 * values are relative to the player's eye at 1/8 game-unit precision;
 * angles use degrees at 1/128 precision. */
typedef struct vr_usercmd_sidecar_s
{
	uint8_t version;
	uint8_t flags;
	int16_t ladder_angles[2]; /* pitch, yaw */
	int16_t weapon_position[3];
	int16_t weapon_angles[3];
	int16_t weapon_velocity[3];
	int16_t offhand_position[3];
	int16_t offhand_angles[3];
	int16_t offhand_velocity[3];
} vr_usercmd_sidecar_t;

/* Clamp before the final conversion: converting an out-of-range float or
 * double to an integer is undefined. */
static inline int16_t VR_UsercmdSidecarQuantize( float value, float scale )
{
	double quantized;

	if( value != value || value < -FLT_MAX || value > FLT_MAX )
		return 0;
	quantized = (double)value * (double)scale;
	if( quantized != quantized )
		return 0;
	quantized = quantized >= 0.0 ? quantized + 0.5 : quantized - 0.5;
	if( quantized >= 32767.0 )
		return 32767;
	if( quantized <= -32768.0 )
		return -32768;
	return (int16_t)quantized;
}

/* Preserve transport-owned ladder fields when a client DLL supplies pose. */
static inline void VR_UsercmdSidecarApplyPose( vr_usercmd_sidecar_t *sample, const vr_usercmd_sidecar_t *pose )
{
	int index;

	if( !sample || !pose || pose->version < VR_USERCMD_SIDECAR_VERSION_MIN ||
		pose->version > VR_USERCMD_SIDECAR_VERSION || !( pose->flags & VR_USERCMD_SIDECAR_POSE_VALID ))
		return;
	for( index = 0; index < 3; ++index )
	{
		sample->weapon_position[index] = pose->weapon_position[index];
		sample->weapon_angles[index] = pose->weapon_angles[index];
		sample->weapon_velocity[index] = pose->weapon_velocity[index];
		sample->offhand_position[index] = pose->offhand_position[index];
		sample->offhand_angles[index] = pose->offhand_angles[index];
		/* a version 1 pose has no off-hand velocity and no game flags */
		sample->offhand_velocity[index] = pose->version >= 2 ? pose->offhand_velocity[index] : 0;
	}
	sample->version = VR_USERCMD_SIDECAR_VERSION;
	sample->flags |= VR_USERCMD_SIDECAR_POSE_VALID;
	if( pose->version >= 2 )
		sample->flags |= pose->flags & VR_USERCMD_SIDECAR_GAME_FLAGS;
}

#define VR_USERCMD_SIDECAR_BEGIN_PM_EXPORT "VR_BeginPMUsercmdSidecar"
#define VR_USERCMD_SIDECAR_END_PM_EXPORT "VR_EndPMUsercmdSidecar"
#define VR_USERCMD_SIDECAR_UPDATE_POSE_EXPORT "VR_UpdateUsercmdVRPose"

typedef void (VR_USERCMD_SIDECAR_CALL *vr_usercmd_sidecar_begin_pm_t)( const vr_usercmd_sidecar_t *sample );
typedef void (VR_USERCMD_SIDECAR_CALL *vr_usercmd_sidecar_end_pm_t)( void );
typedef void (VR_USERCMD_SIDECAR_CALL *vr_usercmd_sidecar_update_pose_t)( void *player, const vr_usercmd_sidecar_t *sample );

/* Optional: the sidecar version a game DLL's callbacks expect. A DLL without it gets version 1 records. */
#define VR_USERCMD_SIDECAR_VERSION_EXPORT "VR_UsercmdSidecarVersion"
typedef uint32_t (VR_USERCMD_SIDECAR_CALL *vr_usercmd_sidecar_version_t)( void );

/* The version to hand a consumer, from its optional version export; 0 = newer than this side knows. */
static inline uint8_t VR_UsercmdSidecarConsumerVersion( vr_usercmd_sidecar_version_t get_version )
{
	uint32_t version = get_version ? get_version() : VR_USERCMD_SIDECAR_VERSION_MIN;

	if( version < VR_USERCMD_SIDECAR_VERSION_MIN || version > VR_USERCMD_SIDECAR_VERSION )
		return 0;
	return (uint8_t)version;
}

/* Copy a current-version sample for a consumer of an older version: fields and flags that version does
 * not know are cleared. Returns 0 (and leaves out cleared) when there is nothing that consumer can use. */
static inline int VR_UsercmdSidecarForConsumer( vr_usercmd_sidecar_t *out, const vr_usercmd_sidecar_t *sample, uint8_t consumer_version )
{
	int index;

	memset( out, 0, sizeof( *out ));
	if( !sample || sample->version != VR_USERCMD_SIDECAR_VERSION ||
		consumer_version < VR_USERCMD_SIDECAR_VERSION_MIN || consumer_version > VR_USERCMD_SIDECAR_VERSION )
		return 0;
	*out = *sample;
	out->version = consumer_version;
	if( consumer_version < 2 )
	{
		out->flags &= VR_USERCMD_SIDECAR_LADDER_VALID | VR_USERCMD_SIDECAR_POSE_VALID;
		for( index = 0; index < 3; ++index )
			out->offhand_velocity[index] = 0;
	}
	return 1;
}

#endif /* VR_USERCMD_SIDECAR_H */
