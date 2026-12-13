#include "luzlink/weapons.h"

#include <algorithm>
#include <cmath>

namespace luzlink {
namespace {

struct Entry {
    uint32_t hash;
    WeaponClass cls;
};
using W = WeaponClass;

// Every weapon of luzhook's data/lists/weaponlist.h (generated from the game's own names).
constexpr Entry kTable[] = {
    // pistols, revolvers, stun guns
    {0x63701876, W::Handgun}, {0x29EB8AE0, W::Handgun}, {0x362C337E, W::Handgun}, {0x58A6DAA2, W::Handgun},
    {0x5875B5DC, W::Handgun}, {0x7F0243FE, W::Handgun}, {0x9FCAD864, W::Handgun}, {0xA0F6D6A7, W::Handgun},
    {0x63900E61, W::Handgun}, {0xB0942FB7, W::Handgun}, {0x796A1F2A, W::Handgun}, {0xA96D4140, W::Handgun},
    {0x40C2BFB8, W::Handgun}, {0xB46F4EFE, W::Handgun}, {0xCECD88AB, W::Handgun}, {0xF591E1D5, W::Handgun},
    // SMGs
    {0x78F78BAD, W::Smg}, {0x5EA6E528, W::Smg}, {0x3B209582, W::Smg}, {0x42A2194A, W::Smg},
    {0x9B877501, W::Smg}, {0xEDDA1BF8, W::Smg}, {0x241C85A2, W::Smg}, {0x817F229B, W::Smg},
    // shotguns
    {0x73C0E6BD, W::Shotgun}, {0xF238661C, W::Shotgun}, {0x2E40179C, W::Shotgun}, {0xA4C51AAE, W::Shotgun},
    {0x218CBD7D, W::Shotgun}, {0x8A47693C, W::Shotgun}, {0x62315124, W::Shotgun}, {0x6EE185AC, W::Shotgun},
    {0xDD26FA33, W::Shotgun}, {0xE33BF980, W::Shotgun}, {0x3A7F4DE1, W::Shotgun}, {0xF6A49C8C, W::Shotgun},
    // assault and tactical rifles
    {0xD20C3144, W::Rifle}, {0xA13BCF8E, W::Rifle}, {0x298D4E30, W::Rifle}, {0x1CDD313E, W::Rifle},
    {0x01B42DD9, W::Rifle}, {0x5DD5E66D, W::Rifle}, {0xB371B958, W::Rifle}, {0xE685E32F, W::Rifle},
    {0xACBF3E81, W::Rifle}, {0xCF339C0D, W::Rifle}, {0x77080F3E, W::Rifle}, {0x5694B416, W::Rifle},
    // sniper rifles
    {0xF6F083A9, W::Sniper}, {0x2F824957, W::Sniper}, {0x13A8DC79, W::Sniper}, {0x3DB03763, W::Sniper},
    {0xC4E9D4ED, W::Sniper},
    // machine guns
    {0xD1882243, W::MachineGun}, {0xF2FB85F4, W::MachineGun},
    // launchers
    {0x9C7767FE, W::Launcher}, {0x7115D13A, W::Launcher}, {0x1FEF3CBD, W::Launcher}, {0x5DDF8E20, W::Launcher},
    {0x9A605B86, W::Launcher},
    // thrown: grenades, and the balls and discs
    {0x82ACE2D4, W::Thrown}, {0xC24E18BF, W::Thrown}, {0x517AB3F0, W::Thrown}, {0x25EAE03C, W::Thrown},
    {0x665A20B5, W::Thrown}, {0x300AEA9F, W::Thrown}, {0xC35C9BF1, W::Thrown}, {0x48281305, W::Thrown},
    {0xB77A8708, W::Thrown}, {0x9BFBEA47, W::Thrown},
    // melee
    {0xA856495A, W::Melee}, {0x29E48687, W::Melee}, {0x304358ED, W::Melee}, {0xE9578D10, W::Melee},
    {0x8D6185FC, W::Melee}, {0x98E79C22, W::Melee}, {0x3BB4EDF6, W::Melee}, {0xF59F9D17, W::Melee},
    {0x573FE73A, W::Melee}, {0xD5B28DE0, W::Melee}, {0x92B24A47, W::Melee}, {0x4969611C, W::Melee},
    {0xD39BACD9, W::Melee}, {0xEC26DA4A, W::Melee}, {0xBB98E9A9, W::Melee}, {0x1F1A340C, W::Melee},
    {0x6B992EEE, W::Melee}, {0xED6E6008, W::Melee}, {0x72E7B75C, W::Melee}, {0x2EDAFB4B, W::Melee},
    {0xDC972F17, W::Melee}, {0x2ADA4BA0, W::Melee}, {0x25DCBACC, W::Melee}, {0xFB1F3128, W::Melee},
    {0x57DF654F, W::Melee}, {0xCD41EFD4, W::Melee}, {0x027DF103, W::Melee}, {0x44B3E022, W::Melee},
    {0xA17B7528, W::Melee}, {0x3DEF9F33, W::Melee}, {0xC64CC482, W::Melee}, {0x8A545EC9, W::Melee},
    {0x6531E559, W::Melee}, {0x535741A4, W::Melee},
    // golf clubs, racket
    {0x0208AC5F, W::Melee}, {0x2B14D923, W::Melee}, {0x1D1EABBB, W::Melee}, {0x6D3C24F6, W::Melee},
    {0x7B806ACE, W::Melee}, {0x74FBF8D2, W::Melee},
    // tools
    {0x9B1C613C, W::Item}, {0xA120AF7B, W::Item}, {0xA6023444, W::Item}, {0xEBA4BBDE, W::Item},
    {0xA2FB1CAE, W::Item}, {0xD17E2826, W::Item}, {0xCCCA787D, W::Item},
};

// A small integer hash (SplitMix-style) for the pellet pattern.
uint32_t mix(uint32_t x) {
    x += 0x9E3779B9u;
    x = (x ^ (x >> 16)) * 0x85EBCA6Bu;
    x = (x ^ (x >> 13)) * 0xC2B2AE35u;
    return x ^ (x >> 16);
}

}  // namespace

WeaponClass weaponClass(uint32_t hash) {
    if (hash == 0) return WeaponClass::Unarmed;
    for (const Entry& e : kTable)
        if (e.hash == hash) return e.cls;
    return WeaponClass::Unknown;
}

const char* weaponClassName(WeaponClass c) {
    switch (c) {
    case WeaponClass::Unarmed: return "unarmed";
    case WeaponClass::Melee: return "melee";
    case WeaponClass::Handgun: return "handgun";
    case WeaponClass::Smg: return "smg";
    case WeaponClass::Shotgun: return "shotgun";
    case WeaponClass::Rifle: return "rifle";
    case WeaponClass::Sniper: return "sniper";
    case WeaponClass::MachineGun: return "machinegun";
    case WeaponClass::Launcher: return "launcher";
    case WeaponClass::Thrown: return "thrown";
    case WeaponClass::Item: return "item";
    case WeaponClass::Unknown: return "unknown";
    }
    return "?";
}

ShotPlan planShots(uint32_t fired, WeaponClass c) {
    ShotPlan p;
    if (!firesBullets(c)) return p;
    p.shots = std::min(fired, kMaxShotsPerState);
    if (c == WeaponClass::Shotgun) {
        p.pellets = kShotgunPellets;
        p.spread = 0.035f;  // about 2 degrees
        p.shots = std::min(p.shots, kMaxBulletsPerState / kShotgunPellets);
    }
    p.shots = std::min(p.shots, kMaxBulletsPerState / p.pellets);
    return p;
}

Vec3 pelletTarget(Vec3 from, Vec3 to, float spread, uint32_t seed, uint32_t index) {
    const Vec3 d = to - from;
    const float len = length(d);
    if (index == 0 || spread <= 0 || !(len > 0.01f) || !std::isfinite(len)) return to;
    const Vec3 f = d * (1.f / len);
    // Two unit vectors across the line of fire.
    const Vec3 ref = std::fabs(f.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    Vec3 u{f.y * ref.z - f.z * ref.y, f.z * ref.x - f.x * ref.z, f.x * ref.y - f.y * ref.x};
    u = u * (1.f / std::max(length(u), 1e-6f));
    const Vec3 v{f.y * u.z - f.z * u.y, f.z * u.x - f.x * u.z, f.x * u.y - f.y * u.x};
    const uint32_t h = mix(seed * 31u + index);
    const float angle = static_cast<float>(h & 0xFFFFu) / 65536.f * 2.f * kPi;
    const float radius = std::sqrt(static_cast<float>(h >> 16) / 65536.f) * std::tan(spread) * len;
    return to + u * (std::cos(angle) * radius) + v * (std::sin(angle) * radius);
}

}  // namespace luzlink
