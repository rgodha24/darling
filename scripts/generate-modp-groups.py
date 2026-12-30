#!/usr/bin/env python3
#
# Copyright (c) 2026 Lubos Dolezel
#
# This file is part of Darling CoreCrypto.
#
# Darling is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
#
# Writes src/ccdh_modp_groups.h: the prime, generator and subgroup order of
# every named Diffie-Hellman group, as big-endian byte arrays.
#
# The MODP groups of RFC 2409 section 6.2 and RFC 3526 (groups 5 and 14-18)
# define their prime as
#     p = 2^n - 2^(n-64) - 1 + 2^64 * (floor(2^(n-130) * pi) + k)
# and give k; the primes are computed from that formula here (pi by Machin's
# formula in integer arithmetic). Their order is the safe prime's (p-1)/2,
# the subgroup of the same groups in RFC 7919. The RFCs print the primes in
# hexadecimal: pass the RFC text files with --check to compare.
#
# RFC 5114 prints p, g and q of its three MODP groups directly. RFC 5114
# also gives the private value length l, the bit length of q.
#
# usage: scripts/generate-modp-groups.py > src/ccdh_modp_groups.h
#        scripts/generate-modp-groups.py --check rfc2409.txt rfc3526.txt

import re
import sys

GROUPS = [
    # name, bits, k
    ('rfc2409group02', 1024, 129093),
    ('rfc3526group05', 1536, 741804),
    ('rfc3526group14', 2048, 124476),
    ('rfc3526group15', 3072, 1690314),
    ('rfc3526group16', 4096, 240904),
    ('rfc3526group17', 6144, 929484),
    ('rfc3526group18', 8192, 4743158),
]

# name, bits, l, p, g, q (RFC 5114 sections 2.1 to 2.3)
RFC5114 = [
    ('RFC 5114 A.1 (1024-bit p)', 1024, 160,
    (
        "b10b8f96a080e01dde92de5eae5d54ec52c99fbcfb06a3c69a6a9dca52d23b616073e28675a23d189838ef1e2ee652c0"
        "13ecb4aea906112324975c3cd49b83bfaccbdd7d90c4bd7098488e9c219a73724effd6fae5644738faa31a4ff55bccc0"
        "a151af5f0dc8b4bd45bf37df365c1a65e68cfda76d4da708df1fb2bc2e4a4371"
    ),
    (
        "a4d1cbd5c3fd34126765a442efb99905f8104dd258ac507fd6406cff14266d31266fea1e5c41564b777e690f5504f213"
        "160217b4b01b886a5e91547f9e2749f4d7fbd7d3b9a92ee1909d0d2263f80a76a6a24c087a091f531dbf0a0169b6a28a"
        "d662a4d18e73afa32d779d5918d08bc8858f4dcef97c2a24855e6eeb22b3b2e5"
    ),
    (
        "f518aa8781a8df278aba4e7d64b7cb9d49462353"
    )),
    ('RFC 5114 A.2 (2048-bit p)', 2048, 224,
    (
        "ad107e1e9123a9d0d660faa79559c51fa20d64e5683b9fd1b54b1597b61d0a75e6fa141df95a56dbaf9a3c407ba1df15"
        "eb3d688a309c180e1de6b85a1274a0a66d3f8152ad6ac2129037c9edefda4df8d91e8fef55b7394b7ad5b7d0b6c12207"
        "c9f98d11ed34dbf6c6ba0b2c8bbc27be6a00e0a0b9c49708b3bf8a317091883681286130bc8985db1602e714415d9330"
        "278273c7de31efdc7310f7121fd5a07415987d9adc0a486dcdf93acc44328387315d75e198c641a480cd86a1b9e587e8"
        "be60e69cc928b2b9c52172e413042e9b23f10b0e16e79763c9b53dcf4ba80a29e3fb73c16b8e75b97ef363e2ffa31f71"
        "cf9de5384e71b81c0ac4dffe0c10e64f"
    ),
    (
        "ac4032ef4f2d9ae39df30b5c8ffdac506cdebe7b89998caf74866a08cfe4ffe3a6824a4e10b9a6f0dd921f01a70c4afa"
        "ab739d7700c29f52c57db17c620a8652be5e9001a8d66ad7c17669101999024af4d027275ac1348bb8a762d0521bc98a"
        "e247150422ea1ed409939d54da7460cdb5f6c6b250717cbef180eb34118e98d119529a45d6f834566e3025e316a330ef"
        "bb77a86f0c1ab15b051ae3d428c8f8acb70a8137150b8eeb10e183edd19963ddd9e263e4770589ef6aa21e7f5f2ff381"
        "b539cce3409d13cd566afbb48d6c019181e1bcfe94b30269edfe72fe9b6aa4bd7b5a0f1c71cfff4c19c418e1f6ec0179"
        "81bc087f2a7065b384b890d3191f2bfa"
    ),
    (
        "801c0d34c58d93fe997177101f80535a4738cebcbf389a99b36371eb"
    )),
    ('RFC 5114 A.3 (2048-bit p)', 2048, 256,
    (
        "87a8e61db4b6663cffbbd19c651959998ceef608660dd0f25d2ceed4435e3b00e00df8f1d61957d4faf7df4561b2aa30"
        "16c3d91134096faa3bf4296d830e9a7c209e0c6497517abd5a8a9d306bcf67ed91f9e6725b4758c022e0b1ef4275bf7b"
        "6c5bfc11d45f9088b941f54eb1e59bb8bc39a0bf12307f5c4fdb70c581b23f76b63acae1caa6b7902d52526735488a0e"
        "f13c6d9a51bfa4ab3ad8347796524d8ef6a167b5a41825d967e144e5140564251ccacb83e6b486f6b3ca3f7971506026"
        "c0b857f689962856ded4010abd0be621c3a3960a54e710c375f26375d7014103a4b54330c198af126116d2276e11715f"
        "693877fad7ef09cadb094ae91e1a1597"
    ),
    (
        "3fb32c9b73134d0b2e77506660edbd484ca7b18f21ef205407f4793a1a0ba12510dbc15077be463fff4fed4aac0bb555"
        "be3a6c1b0c6b47b1bc3773bf7e8c6f62901228f8c28cbb18a55ae31341000a650196f931c77a57f2ddf463e5e9ec144b"
        "777de62aaab8a8628ac376d282d6ed3864e67982428ebc831d14348f6f2f9193b5045af2767164e1dfc967c1fb3f2e55"
        "a4bd1bffe83b9c80d052b985d182ea0adb2a3b7313d3fe14c8484b1e052588b9b7d2bbd2df016199ecd06e1557cd0915"
        "b3353bbb64e0ec377fd028370df92b52c7891428cdc67eb6184b523d1db246c32f63078490f00ef8d647d148d4795451"
        "5e2327cfef98c582664b4c0f6cc41659"
    ),
    (
        "8cf83642a709a097b447997640129da299b1a47d1eb3750ba308b0fe64f5fbd3"
    )),
]


def pi_times_power_of_two(bits):
    """floor(pi * 2^bits)"""
    guard = 64
    one = 1 << (bits + guard)

    def arctan_of_inverse(x):
        term = one // x
        total = term
        x2 = x * x
        k = 1
        while term:
            term //= x2
            part = term // (2 * k + 1)
            total += -part if k % 2 else part
            k += 1
        return total

    return (16 * arctan_of_inverse(5) - 4 * arctan_of_inverse(239)) >> guard


def modp_prime(bits, k):
    return 2**bits - 2**(bits - 64) - 1 + 2**64 * (pi_times_power_of_two(bits - 130) + k)


def rfc_primes(path):
    """{bits: prime} for every hexadecimal prime printed in an RFC text"""
    lines = [l for l in open(path).read().split('\n')
             if '[Page ' not in l and not l.startswith('RFC ') and '\f' not in l]
    text = '\n'.join(lines)
    found = {}
    pattern = (r'prime is:?\s*2\^(\d+)[^\n]*\n(?:[^\n]*\n){0,2}?\s*Its hexadecimal value is:?\s*\n'
               r'((?:\s*[0-9A-F]{8}(?: [0-9A-F]{8})*\s*\n)+)')
    for m in re.finditer(pattern, text):
        found[int(m.group(1))] = int(re.sub(r'\s', '', m.group(2)), 16)
    return found


def check(paths):
    printed = {}
    for path in paths:
        printed.update(rfc_primes(path))
    ok = True
    for name, bits, k in GROUPS:
        same = printed.get(bits) == modp_prime(bits, k)
        ok &= same
        print('%s (%d bits): %s' % (name, bits, 'matches the RFC' if same else 'MISMATCH'))
    return 0 if ok else 1


def emit_array(out, comment, name, data):
    out.write('/* %s */\n' % comment)
    out.write('static const uint8_t modp_%s[%d] = {\n' % (name, len(data)))
    for i in range(0, len(data), 12):
        out.write('\t' + ', '.join('0x%02x' % b for b in data[i:i + 12]) + ',\n')
    out.write('};\n\n')


def generate():
    out = sys.stdout
    out.write('/* Generated by scripts/generate-modp-groups.py; do not edit. */\n\n')
    for name, bits, k in GROUPS:
        p = modp_prime(bits, k)
        assert p.bit_length() == bits
        q = (p - 1) // 2
        assert q.bit_length() == bits - 1
        out.write('/* %d-bit MODP prime: 2^%d - 2^%d - 1 + 2^64 * (floor(2^%d pi) + %d); order (p-1)/2, generator 2. */\n'
                  % (bits, bits, bits - 64, bits - 130, k))
        emit_array(out, '%d-bit prime' % bits, name + '_prime', p.to_bytes(bits // 8, 'big'))
        out.write('/* generator */\nstatic const uint8_t modp_%s_generator[1] = { 0x02 };\n\n' % name)
        emit_array(out, '%d-bit subgroup order (p-1)/2' % (bits - 1), name + '_order', q.to_bytes(bits // 8, 'big'))
    for _, bits, l, p, g, q in RFC5114:
        name = 'rfc5114_modp_%d_%d' % (bits, l)
        p, g, q = bytes.fromhex(p), bytes.fromhex(g), bytes.fromhex(q)
        assert len(p) * 8 == bits
        out.write('/* RFC 5114 %d-bit MODP prime with %d-bit prime order subgroup (sections 2.1 to 2.3). */\n' % (bits, l))
        emit_array(out, '%d-bit prime' % bits, name + '_prime', p)
        emit_array(out, 'generator', name + '_generator', g)
        emit_array(out, '%d-bit subgroup order' % l, name + '_order', q)
    return 0

if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == '--check':
        sys.exit(check(sys.argv[2:]))
    sys.exit(generate())
