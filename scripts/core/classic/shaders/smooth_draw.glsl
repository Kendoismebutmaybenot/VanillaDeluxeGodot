#[compute]
#version 450
// Step 2 of the Smooth look: draws a picture at `scale` times its size. Strong edges become clean curves (rules from
// step 1), colours that belong together flow into each other: every point is a B-spline of the 16 pixels around it that
// only counts those that look like the side of the edge it lies on.
layout(local_size_x = 16, local_size_y = 16) in;
layout(set = 0, binding = 0) uniform sampler2D source;
layout(set = 0, binding = 1) uniform usampler2D rules;
layout(set = 0, binding = 2, std430) readonly buffer List { uint item[]; };
layout(set = 0, binding = 3, rgba8) uniform writeonly image2D result;
layout(set = 0, binding = 4, std430) buffer Todo { uint todo[]; };
layout(push_constant) uniform Push { ivec2 size; int scale; float softness; ivec4 detail; } p;

vec4 T(ivec2 q) { return texelFetch(source, (q + p.size) % p.size, 0); }
float dist(vec4 a, vec4 b) { return dot(abs(a - b), vec4(.30, .55, .15, 1.)); }
const vec4 Ao = vec4(1, -1, -1, 1), Bo = vec4(1, 1, -1, -1), Co = vec4(1.5, .5, -.5, .5), Bx = vec4(.5, 2, -.5, -2), Cx = vec4(1, 1, -.5, 0), By = vec4(2, .5, -2, -.5), Cy = vec4(2, 0, -1, .5);
bvec4 four(uint v) { return notEqual(uvec4(v) & uvec4(1, 2, 4, 8), uvec4(0)); }

vec4 side(ivec2 q, vec2 f) {  // colour of the area this point lies in, before the soft part
	vec4 E = T(q);
	uint r = texelFetch(rules, (q + p.size) % p.size, 0).r;
	if ((r & 0xffffu) == 0u) return E;
	vec4 fx = Ao * f.y + Bo * f.x, fl = Ao * f.y + Bx * f.x, fu = Ao * f.y + By * f.x;
	bvec4 e45i = four(r), e45 = four(r >> 4), e30 = four(r >> 8), e60 = four(r >> 12), px = four(r >> 16);
	const ivec2 h[4] = ivec2[](ivec2(0, 1), ivec2(1, 0), ivec2(0, -1), ivec2(-1, 0)), g[4] = ivec2[](ivec2(1, 0), ivec2(0, -1), ivec2(-1, 0), ivec2(0, 1));
	vec4 best = E;
	float far = 0.;
	for (int k = 0; k < 4; k++) {
		if (e45[k] && fx[k] > Co[k] || e45i[k] && fx[k] > Co[k] + .25 || e30[k] && fl[k] > Cx[k] || e60[k] && fu[k] > Cy[k]) {
			vec4 c = T(q + (px[k] ? g[k] : h[k]));
			float d = dist(E, c);
			if (d >= far) far = d, best = c;
		}
	}
	return best;
}

vec4 weights(float w) { float v = 1. - w; return vec4(v * v * v, 4. - 6. * w * w + 3. * w * w * w, 1. + 3. * w + 3. * w * w - 3. * w * w * w, w * w * w) / 6.; }

vec4 soft(vec2 at, vec4 c) {
	vec2 t = at - .5;
	ivec2 q = ivec2(floor(t));
	vec4 wx = weights(t.x - float(q.x)), wy = weights(t.y - float(q.y)), sum = vec4(0);
	float all = 0., k = 1. / (p.softness * p.softness);
	vec4 base = vec4(0);
	for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
		vec4 n = T(q + ivec2(x - 1, y - 1)), d = (n - c) * vec4(.8, 1., .6, 3.);
		float kernel = wx[x] * wy[y];
		if (p.detail.x != 0) base += n * kernel;
		float w = kernel * exp(-dot(d, d) * k);
		sum += n * w, all += w;
	}
	vec4 colour = mix(c, sum / max(all, 1e-5), clamp(all * 6., 0., 1.));
	if (p.detail.x != 0 && c.a > .99 && base.a > .85) {
		// Use only covered neighbours. Transparent black would give the sprite a white rim.
		vec3 delta = colour.rgb - base.rgb / base.a;
		float d = dot(delta, vec3(.299, .587, .114));
		colour.rgb = clamp(colour.rgb + clamp(d * .64, -.075, .075), 0., colour.a);
	}
	return colour;
}

// Identify complete tiles once per group. Unknown palettes and partial tiles
// keep their regular filter. A negative code carries the spinning coin width.
shared int material;
int identify(ivec2 tile) {
	vec4 top = texelFetch(source, tile + ivec2(7,0), 0);
	if (top.a < .99) return 0;
	vec4 rim = texelFetch(source, tile + ivec2(7,15), 0);
	if (rim.a < .99) return 0;
	vec4 corner = texelFetch(source,tile,0);
	vec4 end = texelFetch(source,tile+ivec2(15),0);
	if (corner.a > .99 && end.a > .99 &&
		distance(texelFetch(source,tile+ivec2(15,12),0),end) < .015 &&
		distance(texelFetch(source,tile+ivec2(12,15),0),end) < .015) {
		// Only the lower right corner stays dark through the entire glint animation.
		if (distance(end.rgb,vec3(.35,.063,.031)) < .025 && corner.r > .40 && corner.r > corner.b+.34) return 3;
		if (distance(end.rgb,vec3(0,.094,.475)) < .025 && corner.b > .49 && corner.b > corner.r+.26) return 3;
	}
	if (corner.a > .01 || end.a > .01) return 0;
	if (top.r > .64 && top.g > .39 && top.b < .49 && rim.g > .23 && rim.b < .14 &&
		texelFetch(source,tile+ivec2(3,0),0).a < .01 && texelFetch(source,tile+ivec2(12,0),0).a < .01 &&
		texelFetch(source,tile+ivec2(0,8),0).a < .01 && texelFetch(source,tile+ivec2(15,8),0).a < .01) {
		for (int x = 1; x <= 6; ++x) {
			vec4 a = texelFetch(source,tile+ivec2(x,8),0);
			vec4 b = texelFetch(source,tile+ivec2(15-x,8),0);
			// A tilted frame has a single extra column on the lit edge.
			if (a.a*b.a < .01) continue;
			if (a.a*b.a > .99 && min(a.r,b.r) > .34 && max(a.b,b.b) < .26) return x-8;
			break;
		}
	}
	vec4 shine = texelFetch(source, tile + ivec2(7,1), 0);
	vec4 pin = texelFetch(source, tile + ivec2(2,2), 0);
	if (distance(rim,pin) > .03) return 0;
	if (distance(top.rgb,vec3(.157,.667,.859)) < .025 && distance(rim.rgb,vec3(.094,.22,.604)) < .025 && shine.r > .8) return 2;
	if (top.r < .78 || top.g < .60 || top.b > .24) return 0;
	return rim.r > .30 && rim.r < .47 && rim.g < .23 && rim.b < .08 && rim.a > .99 &&
		shine.r > .90 && shine.g > .80 && shine.b > .39 && shine.b < .68 ? 1 : 0;
}

// Read the moving lettering from the live tile, including both halves as it wraps.
float mark(ivec2 tile, vec2 pt) {
	vec2 pos = pt - .5;
	ivec2 q = ivec2(floor(pos));
	vec2 f = fract(pos);
	float mask = 0.;
	for (int y = -1; y <= 2; ++y) for (int x = -1; x <= 2; ++x) {
		ivec2 r = q + ivec2(x,y);
		if (r.y < 3 || r.y > 13 || r.x < 1 || r.x > 14) continue;
		vec3 ink = texelFetch(source, tile + r, 0).rgb;
		vec2 d = vec2(x,y) - f;
		mask += step(.86, min(ink.r,min(ink.g, ink.b))) * exp2(-2.65 * dot(d,d));
	}
	return smoothstep(.65, 1.04, mask);
}

float rounded(vec2 pos, float halfSize, float radius) {
	vec2 d = abs(pos) - halfSize + radius;
	return length(max(d, vec2(0))) + min(max(d.x,d.y),0.) - radius;
}
vec4 panel(ivec2 tile, vec2 pt) {
	vec2 pos = pt - 8.;
	float w = .65 / float(p.scale);
	float edge = rounded(pos, 7.98, 1.95);
	float alpha = 1. - smoothstep(-w,w,edge);
	float face = rounded(pos + .24, 6.95, 1.22);
	float shade = clamp(.45 - .036 * pos.x - .045 * pos.y, 0., 1.);
	vec3 gold = mix(vec3(.90,.46,.018),vec3(1.,.84,.10),shade);
	gold += vec3(.035,.08,.09) * (1. - smoothstep(-.2,.2, pos.y + .38 * pos.x + 1.2));
	vec3 bevel = mix(vec3(.48,.19,.005),vec3(1.,.91,.37),smoothstep(-1.,1.,-pos.x-pos.y));
	vec3 col = mix(gold,bevel,smoothstep(-w,w,face));
	col = mix(col,vec3(.43,.16,.01),.86 * smoothstep(-.38,-.1,edge));
	vec2 bolt = abs(pos) - 5.48;
	col = mix(col, vec3(.54,.23,.015), 1. - smoothstep(.39-w,.39+w,length(bolt)));
	col = mix(col, vec3(1.,.95,.58), 1. - smoothstep(.16-w,.16+w,length(bolt+.11*sign(pos))));
	float shadow = mark(tile,pt-vec2(.32,.52));
	col = mix(col,vec3(.53,.22,.012),shadow * .88);
	if (material == 2) col = vec3(.025+.55*col.b,.12+.79*col.g,.28+.68*col.r);
	col = mix(col,vec3(1.,.995,.94),mark(tile,pt));
	return vec4(col*alpha,alpha);
}
vec4 bricks(ivec2 tile, vec2 pt) {
	vec2 grid = vec2(abs(pt.y-8.) < 2.667 ? 3. : 2.,3.);
	vec2 size = 16./grid;
	vec2 local = mod(pt,size);
	vec2 q = abs(local-size*.5)-size*.5+.88;
	float d = length(max(q,vec2(0)))+min(max(q.x,q.y),0.)-.62;
	float w = .65/float(p.scale);
	vec3 seam = texelFetch(source,tile+ivec2(15),0).rgb;
	vec3 gloss = seam.b > seam.r ? vec3(.66,.98,1.) : vec3(1.,.91,.57);
	vec3 clay = seam.b > seam.r ? vec3(.14,.51,.78) : vec3(.85,.49,.06);
	float glint = texelFetch(source,tile+ivec2(floor(pt/size)*size+1.5),0).g;
	float light = smoothstep(.0,.55,min(size.x-local.x,size.y-local.y)-min(local.x,local.y));
	vec3 face = clay * (1.21-.016*(pt.x+pt.y));
	face = mix(face,mix(seam,gloss,light),(.44+.4*glint)*smoothstep(-.8,-.32,d));
	return vec4(mix(face,seam,smoothstep(-w,w,d)),1.);
}
vec4 coin(ivec2 tile, vec2 pt, float radius) {
	vec2 pos = pt-8.;
	vec2 q = pos/vec2(radius,8.);
	float w = .65/float(p.scale);
	float edge = (length(q)-1.)*radius;
	float alpha = 1.-smoothstep(-w,w,edge);
	float turn = clamp((7.-radius)*.4,0.,1.);
	float side = sign(texelFetch(source,tile+ivec2(5,7),0).r-texelFetch(source,tile+ivec2(10,7),0).r);
	q.x += side*turn*.21;
	float r = length(q*vec2(1.+turn*.3,1.));
	float shine = 1.-smoothstep(.16,.23,abs(q.y+.68*q.x+.48));
	vec3 col = mix(vec3(.86,.43,.025),vec3(1.,.91,.18),clamp(.6-.58*q.y-.2*q.x,0.,1.));
	col += vec3(.06,.095,.34)*shine;
	vec3 rim = mix(vec3(.63,.29,.005),vec3(1.,.96,.51),smoothstep(-.5,.45,-q.x-q.y));
	col = mix(col,rim,smoothstep(.72,.81,r));
	col = mix(col,vec3(.57,.28,.008),.85*smoothstep(-.52,-.17,edge));
	float groove = length(vec2(q.x,max(abs(q.y)-.36,0.)));
	col = mix(col,vec3(.67,.32,.02),(1.-smoothstep(.12,.17,groove))*(1.-turn));
	float bar = length(vec2(q.x+.036,max(abs(q.y+.04)-.33,0.)));
	col = mix(col,vec3(1.,1.,.81),(1.-smoothstep(.056,.105,bar))*(1.-turn));
	return vec4(col*alpha,alpha);
}
void main() {
	uint it = item[gl_WorkGroupID.y];
	ivec2 part = ivec2(int(gl_WorkGroupID.x) % p.scale, int(gl_WorkGroupID.x) / p.scale);
	ivec2 o = ivec2(it & 0xffffu, it >> 16) * 16 * p.scale + part * 16 + ivec2(gl_LocalInvocationID.xy);
	ivec2 tile = ivec2(it & 0xffffu, it >> 16) * 16;
	if (p.detail.y != 0 && p.scale >= 3) {
		if (gl_LocalInvocationIndex == 0u) material = identify(tile);
		barrier();
		// The network may be several frames behind. Finish animated tiles now.
		if (material != 0 && gl_WorkGroupID.x == 0u && gl_LocalInvocationIndex == 0u)
			todo[(tile.y/16)*(p.size.x/16)+tile.x/16] = 0u;
		vec2 pt = (vec2(o-tile*p.scale)+.5)/float(p.scale);
		if (material < 0) { imageStore(result,o,coin(tile,pt,float(-material))); return; }
		if (material == 3) { imageStore(result,o,bricks(tile,pt)); return; }
		if (material > 0) { imageStore(result,o,panel(tile,pt)); return; }
	}
	float s = 1. / float(p.scale);
	const vec2 at4[4] = vec2[](vec2(.125, .375), vec2(.625, .125), vec2(.875, .625), vec2(.375, .875));
	vec4 c[4];
	for (int k = 0; k < 4; k++) {
		vec2 at = (vec2(o) + at4[k]) * s;
		ivec2 q = ivec2(floor(at));
		c[k] = side(q, at - vec2(q));
	}
	vec4 sum = vec4(0);
	if (c[0] == c[1] && c[1] == c[2] && c[2] == c[3]) sum = soft((vec2(o) + .5) * s, c[0]);
	else for (int k = 0; k < 4; k++) sum += .25 * soft((vec2(o) + at4[k]) * s, c[k]);
	imageStore(result, o, sum);
}
