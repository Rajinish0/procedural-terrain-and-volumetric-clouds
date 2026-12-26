#include "perlin.h"
#include <random>

float Perlin1d::g(float a) {
	return (1 - std::cos(M_PI * a))/2;
}


float Perlin1d::f(float x) {
	std::cout << x << std::endl;
	float x1 = arr[(int)std::floor(x)];
	float x2 = arr[((int)std::floor(x) + 1) % dim];
	float a = x - std::floor(x);
	return x1 * (1 - g(a)) + x2 * g(a);
}

float Perlin1d::noise(float x) {
	return f(x - dim * ((int)(x / dim)));
}

Perlin1d::Perlin1d(int d, int pers = 0.5, int oct = 4)
	:dim(d), arr(new float[d]), persistence(pers), octaves(oct) {
	for (int i = 0; i < d; ++i)
		arr[i] = std::rand() % 5;
}

float Perlin1d::perlin(float x) {
	float out = 0;
	for (int i = 0; i < octaves; ++i)
		out += (1.0f / (1 << i)) * noise(x * (1 << i));
	return std::min(std::max(out, 0.0f), 1.0f);
}

Perlin1d::~Perlin1d() {
	delete[] arr;
}







myVector::myVector(float x, float y)
	:x(x), y(y) {}

myVector::myVector()
	:x(0), y(0) {}

myVector myVector::operator+(myVector v) {
	return myVector(x + v.x, y + v.y);
}

myVector myVector::operator-(myVector v) {
	return myVector(x - v.x, y - v.y);
}

myVector myVector::operator*(float a) {
	return myVector(a * x, a * y);
}

myVector myVector::operator/(float a) {
	return myVector(x / a, y / a);
}

float myVector::dot(myVector v) {
	return x * v.x + y * v.y;
}

float myVector::mag() {
	return std::pow(x * x + y * y, 0.5);
}

myVector myVector::normalized() {
	return (*this) / this->mag();
}

myVector myVector::rand() {
	// float ang = static_cast <float> (std::rand()) / ((static_cast <float> (RAND_MAX)) / (2 * M_PI));
	std::random_device rd;
	std::mt19937 gen(rd());
	std::uniform_real_distribution<float> dis(0.0f, 2 * M_PI);
	float ang = dis(gen);

	return myVector(std::cos(ang), std::sin(ang));
	//return myVector(std::rand(), std::rand()).normalized(); // bad
}


std::ostream& operator<<(std::ostream& os, myVector& v) {
	os << '(' << v.x << ',' << v.y << ')' << std::endl;
	return os;
}


float Perlin2d::g(float t) {
	return t * t * t * (t * (t * 6 - 15) + 10);
}


template <typename T>
T Perlin2d::lerp(T x1, T x2, float a) {
	return x1 + (x2 - x1) * a;
}

//glm::vec2 Perlin2d::lerp(glm::vec2 x1, glm::vec2 x2, float a) {
//	return x1 + (x2 - x1) * a;
//}

float Perlin2d::grad(int hash, double x, double y) {
	switch (hash & 3) { // get the last two bits
	case 0: return x + y;
	case 1: return -x + y;
	case 2: return x - y;
	case 3: return -x - y;
	default: return 0;
	}
}

glm::vec2 Perlin2d::getGrad(int hash) {
	switch (hash & 3) {
	case 0: return glm::vec2(1.0f, 1.0f);
	case 1: return glm::vec2(-1.0, 1.0f);
	case 2: return glm::vec2(1.0f, -1.0f);
	case 3: return glm::vec2(-1.0f, -1.0f);
	}
}

glm::vec3 Perlin2d::normal(float x, float y) {
	int xi = (int)std::floor(x) & 255;
	int yi = (int)std::floor(y) & 255;

	float xf = x - std::floor(x);
	float yf = y - std::floor(y);

	int h1 = perm[perm[xi] + yi];
	int h2 = perm[perm[xi + 1] + yi];
	int h3 = perm[perm[xi] + yi + 1];
	int h4 = perm[perm[xi + 1] + yi + 1];

	glm::vec2 g1 = getGrad(h1);
	glm::vec2 g2 = getGrad(h2);
	glm::vec2 g3 = getGrad(h3);
	glm::vec2 g4 = getGrad(h4);

	float u = g(xf);
	float v = g(yf);
	// z = f(x, y) -> tangent plane = z = fx(x-x0) + fy(y-y0) + f(x0, y0)
	// -> Normal = <fx, fy -1>
	// perlin2d uses random gradients to generate the terrain 
	// i m interpolating the gradients to the get the gradient at x,y 
	// in the same way gradients are interpolated to the get the height map.


	/*
	* TODO::
	* use cross prods to calculate normals.
	*/
	return glm::vec3(lerp( lerp(g1, g2, u), lerp(g3, g4, u), v ), -1.0f);
}

float Perlin2d::noise(float x, float y) {
	//std::cout << x << "," << y << std::endl;


	//TODO replace %sz with &(sz-1) after tests.
	int xi = (int)std::floor(x) & 255;
	int yi = (int)std::floor(y) & 255;

	//std::cout << xi << "," << yi << std::endl;

	 float xf = x - std::floor(x);
	 float yf = y - std::floor(y);

	 int h1 = perm[perm[xi  ] + yi    ];
	 int h2 = perm[perm[xi+1] + yi    ];
	 int h3 = perm[perm[xi  ] + yi + 1];
	 int h4 = perm[perm[xi+1] + yi + 1];


	 float g1 = grad(h1, xf, yf);
	 float g2 = grad(h2, xf-1, yf);
	 float g3 = grad(h3, xf, yf-1);
	 float g4 = grad(h4, xf-1, yf-1);

	 float u = g(xf);
	 float v = g(yf);
	 return lerp( lerp(g1, g2, u), lerp(g3, g4, u), v );


	//myVector vec = myVector(x - std::floor(x), y - std::floor(y));


	//myVector g0 = grads[p[(yi + p[xi % sz]) % sz]];
	//myVector g1 = grads[p[(yi + p[(xi + 1) % sz]) % sz]];
	//myVector g2 = grads[p[(((yi + 1) % sz) + p[xi % sz]) % sz]];
	//myVector g3 = grads[p[(((yi + 1) % sz) + p[(xi + 1) % sz]) % sz]];

	//float v0 = (vec - myVector(0, 0)).dot(g0);
	//float v1 = (vec - myVector(1, 0)).dot(g1);
	//float v2 = (vec - myVector(0, 1)).dot(g2);
	//float v3 = (vec - myVector(1, 1)).dot(g3);
	//float u = g(vec.x);
	//float v = g(vec.y);

	//return lerp(lerp(v0, v1, u), lerp(v2, v3, u), v);
}


Perlin2d::Perlin2d(int bufferSize, int octaves)
	:grads(bufferSize), octaves(octaves), sz(bufferSize) {
	for (int i = 0; i < bufferSize; ++i) {
		grads[i] = myVector::rand();
		//std::cout << grads[i];
		//std::cout << grads[i].mag() << std::endl;

	}

	for (int i = 0; i < 512; ++i) {
		perm[i] = p[i % 256];
	}
	//p = std::vector<int>(1, 2);
}


float Perlin2d::perlin(float x, float y) {

	float out = 0;
	float a = 1;
	float p = 1;
	float max = 0.0;
	for (int i = 0; i < octaves; ++i) {
		out += p * noise(x * a, y * a);
		p *= 0.5;
		a *= 2;
		max += p; 
	}
	return std::max(0.0f, out / max);
	//out += (1.0f/(1 << i))*noise(x * (1 << i), y * (1 << i) );
	// return std::min(std::max(out, 0.0f), 1.0f);
}

glm::vec3 Perlin2d::noiseWithDerivative(float x, float y) const {
	float fx = std::floor(x), fy = std::floor(y);
	int xi = (int)fx & 255;
	int yi = (int)fy & 255;
	float xf = x - fx;
	float yf = y - fy;

	glm::vec2 ga = getGrad(perm[perm[xi    ] + yi    ]);
	glm::vec2 gb = getGrad(perm[perm[xi + 1] + yi    ]);
	glm::vec2 gc = getGrad(perm[perm[xi    ] + yi + 1]);
	glm::vec2 gd = getGrad(perm[perm[xi + 1] + yi + 1]);

	float a = ga.x * xf          + ga.y * yf;
	float b = gb.x * (xf - 1.0f) + gb.y * yf;
	float c = gc.x * xf          + gc.y * (yf - 1.0f);
	float d = gd.x * (xf - 1.0f) + gd.y * (yf - 1.0f);

	float u  = xf * xf * xf * (xf * (xf * 6.0f - 15.0f) + 10.0f);
	float v  = yf * yf * yf * (yf * (yf * 6.0f - 15.0f) + 10.0f);
	float du = 30.0f * xf * xf * (xf * (xf - 2.0f) + 1.0f);
	float dv = 30.0f * yf * yf * (yf * (yf - 2.0f) + 1.0f);

	float k = a - b - c + d;
	glm::vec2 g = ga + u * (gb - ga) + v * (gc - ga) + u * v * (ga - gb - gc + gd);
	return glm::vec3(
		a + u * (b - a) + v * (c - a) + u * v * k,
		g.x + du * (b - a + v * k),
		g.y + dv * (c - a + u * k)
	);
}

/*
Mountains, cut by a network of winding fjords. The middle of a fjord is where a second, much
larger noise is zero: the contour lines of noise are long smooth curves that never just end.
Across a fjord: deep water, a gentle shore where people can live, then the mountains.
Large regions are calm instead: wide bays with low islands, and green hills behind the shore.
*/
float Perlin2d::terrainHeight(float x, float y, int octaves) const {
	const float WORLD = 200.0f, HEIGHT = 128.0f; // units of the numbers below: world units

	// --- how far away is the middle of the next fjord?
	const float fx = 0.150f * x + 0.052f * y + 3.37f, fy = -0.052f * x + 0.150f * y + 7.81f;
	const glm::vec3 large = noiseWithDerivative(fx, fy);
	const glm::vec3 bends = noiseWithDerivative(2.7f * fx + 11.3f, 2.7f * fy + 5.9f);
	const float value = large.x + 0.22f * bends.x;
	const glm::vec2 slopeOfValue = glm::vec2(large.y, large.z) + 0.22f * 2.7f * glm::vec2(bends.y, bends.z);
	// value / slope is nearly the distance. Where the slope is small two fjords meet in a wide basin
	const float distance = std::fabs(value) / std::max(glm::length(slopeOfValue) * 0.159f, 0.075f) * WORLD;

	// --- 0 in the calm regions, 1 between the high mountains
	const float region = noiseWithDerivative(0.21f * x + 5.13f, 0.21f * y + 12.71f).x;
	const float wild = glm::smoothstep(-0.10f, 0.26f, region + 0.10f * bends.x);

	const float width = 78.0f + 34.0f * (1.0f - wild) + 48.0f * noiseWithDerivative(0.9f * x + 31.7f, 0.9f * y + 2.3f).x
	                          + 16.0f * noiseWithDerivative(2.3f * x + 8.1f, 2.3f * y + 17.9f).x;
	const float shore = 34.0f + 34.0f * bends.x + 22.0f * (1.0f - wild);
	const float inland = distance - std::max(width, 34.0f); // from the shoreline, negative in the water

	// --- mountains
	float sum = 0.0f, amplitude = 1.0f;
	glm::vec2 slope(0.0f);
	for (int i = 0; i < octaves; ++i) {
		glm::vec3 n = noiseWithDerivative(x, y);
		// the first two octaves decide where the mountains are, only the rest is eroded
		if (i >= 2) slope += glm::vec2(n.y, n.z) * 0.6f;
		sum += amplitude * n.x / (1.0f + glm::dot(slope, slope));
		amplitude *= 0.5f;
		// doubling + rotating hides the grid alignment of the noise
		float nx = i < 1 ? 2.0f * x : 1.6f * x - 1.2f * y;
		y        = i < 1 ? 2.0f * y : 1.2f * x + 1.6f * y;
		x = nx;
	}
	auto mountain = [](float s){
		// flat valleys, steep peaks, softly limited to 1
		const float h = 1.25f * std::pow(std::max(s, 0.0f), 1.65f);
		return h < 0.7f ? h : 1.0f - 0.3f * std::exp(-(h - 0.7f) / 0.3f);
	};

	if (inland < 0.0f) {
		// the bottom of the fjord, and a few small islands where it is wide
		const float bottom = 5.0f - 36.0f * (1.0f - std::exp(inland / 26.0f)) + 2.0f * sum;
		const float island = (mountain(sum - 0.12f) * HEIGHT * (0.35f + 0.65f * wild) + 6.0f) * glm::smoothstep(-22.0f, -48.0f, inland) - 6.0f;
		return std::max(bottom, sum > 0.12f ? island : bottom) / HEIGHT;
	}
	const float ground = 5.0f + 2.6f * (1.0f - std::exp(-inland / 9.0f)) + 0.085f * std::min(inland, 90.0f) + 5.0f * sum * glm::smoothstep(0.0f, 30.0f, inland)
	                   + 2.0f * sum * glm::smoothstep(30.0f, 0.0f, inland);
	const float rise = glm::smoothstep(shore, shore + 105.0f, inland);
	if (rise <= 0.0f) return ground / HEIGHT;
	const float peaks = wild > 0.0f ? mountain(0.92f * sum + 0.27f + 0.12f * rise) : 0.0f;
	// round hills: the fine octaves hardly count, only their sum does
	const float hills = (ground + 26.0f * glm::smoothstep(-0.25f, 0.65f, sum) - 3.0f) / HEIGHT;
	return glm::mix(ground / HEIGHT, std::max(glm::mix(hills, peaks, wild), ground / HEIGHT * 0.7f), rise);
}

Perlin2d::~Perlin2d() {
	// delete[] grads;
}