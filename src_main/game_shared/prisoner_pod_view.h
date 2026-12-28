#pragma once

extern float RemapAngleRange( float startInterval, float endInterval, float value );

// Keep the player's look direction relative to the moving eye attachment
// while damping small pitch and roll changes on both sides of prediction.
inline void PodViewAngles( QAngle attachment, QAngle &view )
{
	matrix3x4_t eyes, camera, inverse, relative, result;
	AngleMatrix( attachment, eyes );
	AngleMatrix( view, camera );
	MatrixInvert( eyes, inverse );
	ConcatTransforms( inverse, camera, relative );
	attachment.x = RemapAngleRange( 10, 45, attachment.x );
	attachment.z = RemapAngleRange( 5, 45, attachment.z );
	AngleMatrix( attachment, eyes );
	ConcatTransforms( eyes, relative, result );
	MatrixAngles( result, view );
}
