#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

// SDR sRGB control-lane color math. No Qt/libobs dependency.
// OKLab matrices: https://bottosson.github.io/posts/oklab/
// Rgb uses normalized encoded sRGB, Rgba uses straight alpha.
namespace starter::runtime::color {
struct Rgb {
	double r, g, b;
};
struct Rgba {
	Rgb rgb;
	double a;
};
struct Lab {
	double l, a, b;
};
struct Lch {
	double l, c, h; // hue in degrees
};
enum class Space { srgb, linear, oklab };
inline constexpr double pi = 3.14159265358979323846;
inline double clamp(double n) noexcept
{
	return std::clamp(n, 0., 1.);
}
inline bool unit(double n) noexcept
{
	return std::isfinite(n) && n >= 0 && n <= 1;
}
inline bool valid(Rgb v) noexcept
{
	return unit(v.r) && unit(v.g) && unit(v.b);
}
inline bool valid(Rgba v) noexcept
{
	return valid(v.rgb) && unit(v.a);
}
// Low-level conversion helpers require finite normalized input.
inline uint8_t byte(double n) noexcept
{
	return std::isfinite(n) ? static_cast<uint8_t>(std::floor(clamp(n) * 255. + .5)) : 0;
}
inline double linear(double v) noexcept
{
	return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4);
}
inline double srgb(double v) noexcept
{
	return v <= .0031308 ? 12.92 * v : 1.055 * std::pow(v, 1. / 2.4) - .055;
}
inline Rgb decode(Rgb v) noexcept
{
	return {linear(v.r), linear(v.g), linear(v.b)};
}
inline Rgb encode(Rgb v) noexcept
{
	return {clamp(srgb(v.r)), clamp(srgb(v.g)), clamp(srgb(v.b))};
}
inline Lab to_lab(Rgb v) noexcept
{
	const auto [r, g, b] = decode(v);
	const auto l = std::cbrt(.4122214708 * r + .5363325363 * g + .0514459929 * b);
	const auto m = std::cbrt(.2119034982 * r + .6806995451 * g + .1073969566 * b);
	const auto s = std::cbrt(.0883024619 * r + .2817188376 * g + .6299787005 * b);
	return {.2104542553 * l + .7936177850 * m - .0040720468 * s,
		1.9779984951 * l - 2.4285922050 * m + .4505937099 * s,
		.0259040371 * l + .7827717662 * m - .8086757660 * s};
}
inline Lch to_lch(Lab v) noexcept
{
	return {v.l, std::hypot(v.a, v.b), std::atan2(v.b, v.a) * 180. / pi};
}
inline Rgb lab_to_linear(Lab v) noexcept
{
	auto l = v.l + .3963377774 * v.a + .2158037573 * v.b;
	auto m = v.l - .1055613458 * v.a - .0638541728 * v.b;
	auto s = v.l - .0894841775 * v.a - 1.2914855480 * v.b;
	l = l * l * l;
	m = m * m * m;
	s = s * s * s;
	return {4.0767416621 * l - 3.3077115913 * m + .2309699292 * s,
		-1.2684380046 * l + 2.6097574011 * m - .3413193965 * s,
		-.0041960863 * l - .7034186147 * m + 1.7076147010 * s};
}
// Match Colorway's constant-lightness/hue chroma reduction, not CSS
// local-MINDE. No clipping until the fitted result is encoded.
inline std::optional<Rgb> fit(Lch v) noexcept
{
	if (!std::isfinite(v.l) || !std::isfinite(v.c) || !std::isfinite(v.h))
		return std::nullopt;
	v.l = clamp(v.l);
	if (v.l == 0 || v.l == 1)
		return Rgb{v.l, v.l, v.l};
	const auto angle = std::fmod(v.h, 360.) * pi / 180.;
	const auto at = [&](double c) {
		return lab_to_linear({v.l, c * std::cos(angle), c * std::sin(angle)});
	};
	const auto inside = [](Rgb rgb) {
		const auto channel = [](double n) {
			return n >= -1e-7 && n <= 1 + 1e-7;
		};
		return channel(rgb.r) && channel(rgb.g) && channel(rgb.b);
	};
	double lo = 0, hi = std::clamp(v.c, 0., .5);
	auto rgb = at(hi);
	if (!inside(rgb)) {
		for (int i = 0; i < 28; ++i) {
			const auto mid = (lo + hi) / 2;
			if (inside(at(mid)))
				lo = mid;
			else
				hi = mid;
		}
		rgb = at(lo);
	}
	return encode(rgb);
}
inline std::optional<Rgb> mix(Rgb from, Rgb to, double t, Space space = Space::oklab) noexcept
{
	if (!valid(from) || !valid(to) || !std::isfinite(t) ||
	    (space != Space::srgb && space != Space::linear && space != Space::oklab))
		return std::nullopt;
	t = clamp(t);
	if (t == 0)
		return from;
	if (t == 1)
		return to;
	const auto lerp = [t](double a, double b) {
		return a + (b - a) * t;
	};
	if (space == Space::oklab) {
		const auto a = to_lab(from), b = to_lab(to);
		return fit(to_lch({lerp(a.l, b.l), lerp(a.a, b.a), lerp(a.b, b.b)}));
	}
	if (space == Space::linear) {
		from = decode(from);
		to = decode(to);
	}
	const Rgb result{lerp(from.r, to.r), lerp(from.g, to.g), lerp(from.b, to.b)};
	return space == Space::linear ? encode(result) : result;
}
inline std::optional<Rgba> over(Rgba source, Rgba destination, Space space = Space::linear) noexcept
{
	if (!valid(source) || !valid(destination) || (space != Space::linear && space != Space::srgb))
		return std::nullopt;
	const auto a = source.a + destination.a * (1 - source.a);
	if (a == 0)
		return Rgba{{0, 0, 0}, 0};
	auto s = source.rgb, d = destination.rgb;
	if (space == Space::linear) {
		s = decode(s);
		d = decode(d);
	}
	const auto channel = [&](double x, double y) {
		return clamp((x * source.a + y * destination.a * (1 - source.a)) / a);
	};
	const Rgb result{channel(s.r, d.r), channel(s.g, d.g), channel(s.b, d.b)};
	return Rgba{space == Space::linear ? encode(result) : result, clamp(a)};
}
inline double luminance(Rgb v) noexcept
{
	const auto [r, g, b] = decode(v);
	return .2126 * r + .7152 * g + .0722 * b;
}
inline double contrast(Rgb a, Rgb b) noexcept
{
	const auto x = luminance(a), y = luminance(b);
	return (std::max(x, y) + .05) / (std::min(x, y) + .05);
}
inline double distance(Rgb a, Rgb b) noexcept
{
	const auto x = to_lab(a), y = to_lab(b);
	return std::hypot(x.l - y.l, x.a - y.a, x.b - y.b);
}
} // namespace starter::runtime::color
