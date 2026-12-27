// Several players walk in the same plane, so their heads would cut into each other when they pass. While two of them overlap, each lies in
// a thin layer of depth of his own. Only his depth changes: his place in the picture stays, and so do his feet on the ground.
instance uniform vec4 in_row : instance_index(9) = vec4(0.0);       // x: 1 = on, y: depth of his middle in the level, z: his layer

vec4 row_place(mat4 projection, mat4 view, vec4 eye, bool shadow) {
	vec4 at = projection * eye;
	if (in_row.x > 0.5 && !shadow) {
		float middle = (view * vec4(0.0, 0.0, in_row.y, 1.0)).z;
		vec4 deep = projection * vec4(eye.xy, middle + (eye.z - middle) * 0.08 + in_row.z, 1.0);
		at.z = deep.z / deep.w * at.w;
	}
	return at;
}
