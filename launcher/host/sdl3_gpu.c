/*
 * SDL3 GPU API 3D draw-list backend using embedded SPIR-V 1.0 (Vulkan) and
 * Metal Shading Language (MSL) shaders, transfer buffer uploads, pipeline
 * state caching, and offscreen color+depth targets with readback.
 *
 * SPDX-License-Identifier: MIT
 */

#include "sdl3_gpu.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t sdl3_vs_spirv[] = {
  0x07230203u, 0x00010000u, 0x00080001u, 0x00000031u, 0x00000000u, 0x00020011u, 0x00000001u, 0x0003000eu,
  0x00000000u, 0x00000001u, 0x000b000fu, 0x00000000u, 0x00000001u, 0x6e69616du, 0x00000000u, 0x00000002u,
  0x00000003u, 0x00000004u, 0x00000005u, 0x00000006u, 0x00000007u, 0x00040047u, 0x00000002u, 0x0000001eu,
  0x00000000u, 0x00040047u, 0x00000003u, 0x0000001eu, 0x00000001u, 0x00040047u, 0x00000004u, 0x0000001eu,
  0x00000002u, 0x00050048u, 0x00000012u, 0x00000000u, 0x0000000bu, 0x00000000u, 0x00030047u, 0x00000012u,
  0x00000002u, 0x00040047u, 0x00000006u, 0x0000001eu, 0x00000000u, 0x00040047u, 0x00000007u, 0x0000001eu,
  0x00000001u, 0x00050048u, 0x00000016u, 0x00000000u, 0x00000023u, 0x00000000u, 0x00030047u, 0x00000016u,
  0x00000002u, 0x00040047u, 0x00000008u, 0x00000022u, 0x00000001u, 0x00040047u, 0x00000008u, 0x00000021u,
  0x00000000u, 0x00020013u, 0x00000009u, 0x00030021u, 0x0000000au, 0x00000009u, 0x00030016u, 0x0000000bu,
  0x00000020u, 0x00040017u, 0x0000000cu, 0x0000000bu, 0x00000004u, 0x00020014u, 0x0000000du, 0x00040015u,
  0x0000000eu, 0x00000020u, 0x00000001u, 0x0004002bu, 0x0000000eu, 0x0000000fu, 0x00000000u, 0x0004002bu,
  0x0000000bu, 0x00000010u, 0x3f800000u, 0x0004002bu, 0x0000000bu, 0x00000011u, 0x358637bdu, 0x0003001eu,
  0x00000012u, 0x0000000cu, 0x00040020u, 0x00000013u, 0x00000003u, 0x00000012u, 0x00040020u, 0x00000014u,
  0x00000003u, 0x0000000cu, 0x00040020u, 0x00000015u, 0x00000001u, 0x0000000cu, 0x0003001eu, 0x00000016u,
  0x0000000cu, 0x00040020u, 0x00000017u, 0x00000002u, 0x00000016u, 0x00040020u, 0x00000018u, 0x00000002u,
  0x0000000cu, 0x0004003bu, 0x00000015u, 0x00000002u, 0x00000001u, 0x0004003bu, 0x00000015u, 0x00000003u,
  0x00000001u, 0x0004003bu, 0x00000015u, 0x00000004u, 0x00000001u, 0x0004003bu, 0x00000013u, 0x00000005u,
  0x00000003u, 0x0004003bu, 0x00000014u, 0x00000006u, 0x00000003u, 0x0004003bu, 0x00000014u, 0x00000007u,
  0x00000003u, 0x0004003bu, 0x00000017u, 0x00000008u, 0x00000002u, 0x00050036u, 0x00000009u, 0x00000001u,
  0x00000000u, 0x0000000au, 0x000200f8u, 0x00000019u, 0x0004003du, 0x0000000cu, 0x0000001au, 0x00000002u,
  0x0004003du, 0x0000000cu, 0x0000001bu, 0x00000003u, 0x0004003du, 0x0000000cu, 0x0000001cu, 0x00000004u,
  0x00050041u, 0x00000018u, 0x0000001du, 0x00000008u, 0x0000000fu, 0x0004003du, 0x0000000cu, 0x0000001eu,
  0x0000001du, 0x00050051u, 0x0000000bu, 0x0000001fu, 0x0000001au, 0x00000000u, 0x00050051u, 0x0000000bu,
  0x00000020u, 0x0000001au, 0x00000001u, 0x00050051u, 0x0000000bu, 0x00000021u, 0x0000001au, 0x00000002u,
  0x00050051u, 0x0000000bu, 0x00000022u, 0x0000001au, 0x00000003u, 0x00050051u, 0x0000000bu, 0x00000023u,
  0x0000001eu, 0x00000000u, 0x00050051u, 0x0000000bu, 0x00000024u, 0x0000001eu, 0x00000001u, 0x000500bau,
  0x0000000du, 0x00000025u, 0x00000022u, 0x00000011u, 0x000600a9u, 0x0000000bu, 0x00000026u, 0x00000025u,
  0x00000022u, 0x00000010u, 0x00050088u, 0x0000000bu, 0x00000027u, 0x00000010u, 0x00000026u, 0x00050085u,
  0x0000000bu, 0x00000028u, 0x0000001fu, 0x00000023u, 0x00050083u, 0x0000000bu, 0x00000029u, 0x00000028u,
  0x00000010u, 0x00050085u, 0x0000000bu, 0x0000002au, 0x00000020u, 0x00000024u, 0x00050083u, 0x0000000bu,
  0x0000002bu, 0x00000010u, 0x0000002au, 0x00050085u, 0x0000000bu, 0x0000002cu, 0x00000029u, 0x00000027u,
  0x00050085u, 0x0000000bu, 0x0000002du, 0x0000002bu, 0x00000027u, 0x00050085u, 0x0000000bu, 0x0000002eu,
  0x00000021u, 0x00000027u, 0x00070050u, 0x0000000cu, 0x0000002fu, 0x0000002cu, 0x0000002du, 0x0000002eu,
  0x00000027u, 0x00050041u, 0x00000014u, 0x00000030u, 0x00000005u, 0x0000000fu, 0x0003003eu, 0x00000030u,
  0x0000002fu, 0x0003003eu, 0x00000006u, 0x0000001bu, 0x0003003eu, 0x00000007u, 0x0000001cu, 0x000100fdu,
  0x00010038u
};

static const uint32_t sdl3_fs_spirv[] = {
  0x07230203u, 0x00010000u, 0x00080001u, 0x00000084u, 0x00000000u, 0x00020011u, 0x00000001u, 0x0003000eu,
  0x00000000u, 0x00000001u, 0x0008000fu, 0x00000004u, 0x00000001u, 0x6e69616du, 0x00000000u, 0x00000002u,
  0x00000003u, 0x00000004u, 0x00030010u, 0x00000001u, 0x00000007u, 0x00040047u, 0x00000002u, 0x0000001eu,
  0x00000000u, 0x00040047u, 0x00000003u, 0x0000001eu, 0x00000001u, 0x00040047u, 0x00000004u, 0x0000001eu,
  0x00000000u, 0x00040047u, 0x00000005u, 0x00000022u, 0x00000002u, 0x00040047u, 0x00000005u, 0x00000021u,
  0x00000000u, 0x00050048u, 0x00000014u, 0x00000000u, 0x00000023u, 0x00000000u, 0x00050048u, 0x00000014u,
  0x00000001u, 0x00000023u, 0x00000010u, 0x00050048u, 0x00000014u, 0x00000002u, 0x00000023u, 0x00000020u,
  0x00030047u, 0x00000014u, 0x00000002u, 0x00040047u, 0x00000006u, 0x00000022u, 0x00000003u, 0x00040047u,
  0x00000006u, 0x00000021u, 0x00000000u, 0x00020013u, 0x00000007u, 0x00030021u, 0x00000008u, 0x00000007u,
  0x00020014u, 0x00000009u, 0x00040015u, 0x0000000au, 0x00000020u, 0x00000001u, 0x00030016u, 0x0000000bu,
  0x00000020u, 0x00040017u, 0x0000000cu, 0x0000000bu, 0x00000002u, 0x00040017u, 0x0000000du, 0x0000000bu,
  0x00000003u, 0x00040017u, 0x0000000eu, 0x0000000bu, 0x00000004u, 0x00090019u, 0x0000000fu, 0x0000000bu,
  0x00000001u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000000u, 0x0003001bu, 0x00000010u,
  0x0000000fu, 0x00040020u, 0x00000011u, 0x00000000u, 0x00000010u, 0x00040020u, 0x00000012u, 0x00000001u,
  0x0000000eu, 0x00040020u, 0x00000013u, 0x00000003u, 0x0000000eu, 0x0005001eu, 0x00000014u, 0x0000000eu,
  0x0000000eu, 0x0000000eu, 0x00040020u, 0x00000015u, 0x00000002u, 0x00000014u, 0x00040020u, 0x00000016u,
  0x00000002u, 0x0000000eu, 0x00030029u, 0x00000009u, 0x00000017u, 0x0003002au, 0x00000009u, 0x00000018u,
  0x0004002bu, 0x0000000au, 0x00000019u, 0x00000000u, 0x0004002bu, 0x0000000au, 0x0000001au, 0x00000001u,
  0x0004002bu, 0x0000000au, 0x0000001bu, 0x00000002u, 0x0004002bu, 0x0000000au, 0x0000001cu, 0x00000003u,
  0x0004002bu, 0x0000000au, 0x0000001du, 0x00000004u, 0x0004002bu, 0x0000000au, 0x0000001eu, 0x00000005u,
  0x0004002bu, 0x0000000au, 0x0000001fu, 0x00000006u, 0x0004002bu, 0x0000000au, 0x00000020u, 0x00000007u,
  0x0004002bu, 0x0000000bu, 0x00000021u, 0x00000000u, 0x0004002bu, 0x0000000bu, 0x00000022u, 0x3f000000u,
  0x0004002bu, 0x0000000bu, 0x00000023u, 0x3f800000u, 0x0004002bu, 0x0000000bu, 0x00000024u, 0x437f0000u,
  0x0004003bu, 0x00000012u, 0x00000002u, 0x00000001u, 0x0004003bu, 0x00000012u, 0x00000003u, 0x00000001u,
  0x0004003bu, 0x00000013u, 0x00000004u, 0x00000003u, 0x0004003bu, 0x00000011u, 0x00000005u, 0x00000000u,
  0x0004003bu, 0x00000015u, 0x00000006u, 0x00000002u, 0x00050036u, 0x00000007u, 0x00000001u, 0x00000000u,
  0x00000008u, 0x000200f8u, 0x00000025u, 0x0004003du, 0x0000000eu, 0x00000026u, 0x00000002u, 0x0004003du,
  0x0000000eu, 0x00000027u, 0x00000003u, 0x00050041u, 0x00000016u, 0x00000028u, 0x00000006u, 0x00000019u,
  0x0004003du, 0x0000000eu, 0x00000029u, 0x00000028u, 0x00050041u, 0x00000016u, 0x0000002au, 0x00000006u,
  0x0000001au, 0x0004003du, 0x0000000eu, 0x0000002bu, 0x0000002au, 0x00050041u, 0x00000016u, 0x0000002cu,
  0x00000006u, 0x0000001bu, 0x0004003du, 0x0000000eu, 0x0000002du, 0x0000002cu, 0x00050051u, 0x0000000bu,
  0x0000002eu, 0x00000027u, 0x00000000u, 0x00050051u, 0x0000000bu, 0x0000002fu, 0x00000027u, 0x00000001u,
  0x00050051u, 0x0000000bu, 0x00000030u, 0x00000027u, 0x00000002u, 0x00050050u, 0x0000000cu, 0x00000031u,
  0x0000002eu, 0x0000002fu, 0x0004003du, 0x00000010u, 0x00000032u, 0x00000005u, 0x00050057u, 0x0000000eu,
  0x00000033u, 0x00000032u, 0x00000031u, 0x00050051u, 0x0000000bu, 0x00000034u, 0x00000026u, 0x00000000u,
  0x00050051u, 0x0000000bu, 0x00000035u, 0x00000026u, 0x00000001u, 0x00050051u, 0x0000000bu, 0x00000036u,
  0x00000026u, 0x00000002u, 0x00050051u, 0x0000000bu, 0x00000037u, 0x00000026u, 0x00000003u, 0x00050051u,
  0x0000000bu, 0x00000038u, 0x00000033u, 0x00000000u, 0x00050051u, 0x0000000bu, 0x00000039u, 0x00000033u,
  0x00000001u, 0x00050051u, 0x0000000bu, 0x0000003au, 0x00000033u, 0x00000002u, 0x00050051u, 0x0000000bu,
  0x0000003bu, 0x00000033u, 0x00000003u, 0x00050085u, 0x0000000eu, 0x0000003cu, 0x00000026u, 0x00000033u,
  0x00050085u, 0x0000000bu, 0x0000003du, 0x00000037u, 0x0000003bu, 0x00070050u, 0x0000000eu, 0x0000003eu,
  0x00000038u, 0x00000039u, 0x0000003au, 0x0000003du, 0x00050051u, 0x0000000bu, 0x0000003fu, 0x00000029u,
  0x00000000u, 0x00050051u, 0x0000000bu, 0x00000040u, 0x00000029u, 0x00000001u, 0x00050051u, 0x0000000bu,
  0x00000041u, 0x00000029u, 0x00000002u, 0x00050051u, 0x0000000bu, 0x00000042u, 0x00000029u, 0x00000003u,
  0x00050051u, 0x0000000bu, 0x00000043u, 0x0000002bu, 0x00000000u, 0x000500bau, 0x00000009u, 0x00000044u,
  0x00000040u, 0x00000022u, 0x000600a9u, 0x0000000eu, 0x00000045u, 0x00000044u, 0x0000003eu, 0x0000003cu,
  0x000500bau, 0x00000009u, 0x00000046u, 0x0000003fu, 0x00000022u, 0x000600a9u, 0x0000000eu, 0x00000047u,
  0x00000046u, 0x00000045u, 0x00000026u, 0x00050051u, 0x0000000bu, 0x00000048u, 0x00000047u, 0x00000003u,
  0x000500bau, 0x00000009u, 0x00000049u, 0x00000048u, 0x00000021u, 0x000600a9u, 0x0000000bu, 0x0000004au,
  0x00000049u, 0x00000048u, 0x00000021u, 0x000500b8u, 0x00000009u, 0x0000004bu, 0x0000004au, 0x00000023u,
  0x000600a9u, 0x0000000bu, 0x0000004cu, 0x0000004bu, 0x0000004au, 0x00000023u, 0x00050085u, 0x0000000bu,
  0x0000004du, 0x0000004cu, 0x00000024u, 0x00050081u, 0x0000000bu, 0x0000004eu, 0x0000004du, 0x00000022u,
  0x0004006eu, 0x0000000au, 0x0000004fu, 0x0000004eu, 0x000500bau, 0x00000009u, 0x00000050u, 0x00000043u,
  0x00000021u, 0x000600a9u, 0x0000000bu, 0x00000051u, 0x00000050u, 0x00000043u, 0x00000021u, 0x000500b8u,
  0x00000009u, 0x00000052u, 0x00000051u, 0x00000023u, 0x000600a9u, 0x0000000bu, 0x00000053u, 0x00000052u,
  0x00000051u, 0x00000023u, 0x00050085u, 0x0000000bu, 0x00000054u, 0x00000053u, 0x00000024u, 0x00050081u,
  0x0000000bu, 0x00000055u, 0x00000054u, 0x00000022u, 0x0004006eu, 0x0000000au, 0x00000056u, 0x00000055u,
  0x00050081u, 0x0000000bu, 0x00000057u, 0x00000042u, 0x00000022u, 0x0004006eu, 0x0000000au, 0x00000058u,
  0x00000057u, 0x000500b1u, 0x00000009u, 0x00000059u, 0x0000004fu, 0x00000056u, 0x000500b3u, 0x00000009u,
  0x0000005au, 0x0000004fu, 0x00000056u, 0x000500aau, 0x00000009u, 0x0000005bu, 0x0000004fu, 0x00000056u,
  0x000500afu, 0x00000009u, 0x0000005cu, 0x0000004fu, 0x00000056u, 0x000500adu, 0x00000009u, 0x0000005du,
  0x0000004fu, 0x00000056u, 0x000500abu, 0x00000009u, 0x0000005eu, 0x0000004fu, 0x00000056u, 0x000500aau,
  0x00000009u, 0x0000005fu, 0x00000058u, 0x0000001au, 0x000500aau, 0x00000009u, 0x00000060u, 0x00000058u,
  0x0000001bu, 0x000500aau, 0x00000009u, 0x00000061u, 0x00000058u, 0x0000001cu, 0x000500aau, 0x00000009u,
  0x00000062u, 0x00000058u, 0x0000001du, 0x000500aau, 0x00000009u, 0x00000063u, 0x00000058u, 0x0000001eu,
  0x000500aau, 0x00000009u, 0x00000064u, 0x00000058u, 0x0000001fu, 0x000500aau, 0x00000009u, 0x00000065u,
  0x00000058u, 0x00000020u, 0x000600a9u, 0x00000009u, 0x00000066u, 0x0000005fu, 0x00000018u, 0x00000017u,
  0x000600a9u, 0x00000009u, 0x00000067u, 0x00000060u, 0x00000059u, 0x00000066u, 0x000600a9u, 0x00000009u,
  0x00000068u, 0x00000061u, 0x0000005au, 0x00000067u, 0x000600a9u, 0x00000009u, 0x00000069u, 0x00000062u,
  0x0000005bu, 0x00000068u, 0x000600a9u, 0x00000009u, 0x0000006au, 0x00000063u, 0x0000005cu, 0x00000069u,
  0x000600a9u, 0x00000009u, 0x0000006bu, 0x00000064u, 0x0000005du, 0x0000006au, 0x000600a9u, 0x00000009u,
  0x0000006cu, 0x00000065u, 0x0000005eu, 0x0000006bu, 0x000300f7u, 0x0000006eu, 0x00000000u, 0x000400fau,
  0x0000006cu, 0x0000006eu, 0x0000006du, 0x000200f8u, 0x0000006du, 0x000100fcu, 0x000200f8u, 0x0000006eu,
  0x000500bau, 0x00000009u, 0x0000006fu, 0x00000030u, 0x00000021u, 0x000600a9u, 0x0000000bu, 0x00000070u,
  0x0000006fu, 0x00000030u, 0x00000021u, 0x000500b8u, 0x00000009u, 0x00000071u, 0x00000070u, 0x00000023u,
  0x000600a9u, 0x0000000bu, 0x00000072u, 0x00000071u, 0x00000070u, 0x00000023u, 0x00050051u, 0x0000000bu,
  0x00000073u, 0x00000047u, 0x00000000u, 0x00050051u, 0x0000000bu, 0x00000074u, 0x00000047u, 0x00000001u,
  0x00050051u, 0x0000000bu, 0x00000075u, 0x00000047u, 0x00000002u, 0x00050051u, 0x0000000bu, 0x00000076u,
  0x0000002du, 0x00000000u, 0x00050051u, 0x0000000bu, 0x00000077u, 0x0000002du, 0x00000001u, 0x00050051u,
  0x0000000bu, 0x00000078u, 0x0000002du, 0x00000002u, 0x00060050u, 0x0000000du, 0x00000079u, 0x00000073u,
  0x00000074u, 0x00000075u, 0x00060050u, 0x0000000du, 0x0000007au, 0x00000076u, 0x00000077u, 0x00000078u,
  0x00050083u, 0x0000000du, 0x0000007bu, 0x00000079u, 0x0000007au, 0x0005008eu, 0x0000000du, 0x0000007cu,
  0x0000007bu, 0x00000072u, 0x00050081u, 0x0000000du, 0x0000007du, 0x0000007au, 0x0000007cu, 0x00050051u,
  0x0000000bu, 0x0000007eu, 0x0000007du, 0x00000000u, 0x00050051u, 0x0000000bu, 0x0000007fu, 0x0000007du,
  0x00000001u, 0x00050051u, 0x0000000bu, 0x00000080u, 0x0000007du, 0x00000002u, 0x00070050u, 0x0000000eu,
  0x00000081u, 0x0000007eu, 0x0000007fu, 0x00000080u, 0x00000048u, 0x000500bau, 0x00000009u, 0x00000082u,
  0x00000041u, 0x00000022u, 0x000600a9u, 0x0000000eu, 0x00000083u, 0x00000082u, 0x00000081u, 0x00000047u,
  0x0003003eu, 0x00000004u, 0x00000083u, 0x000100fdu, 0x00010038u
};

static const char sdl3_vs_msl[] =
  "#include <metal_stdlib>\n"
  "using namespace metal;\n"
  "struct VsIn {\n"
  "  float4 in_pos [[attribute(0)]];\n"
  "  float4 in_color [[attribute(1)]];\n"
  "  float4 in_uv_fog [[attribute(2)]];\n"
  "};\n"
  "struct VsOut {\n"
  "  float4 position [[position]];\n"
  "  float4 v_color [[user(locn0)]];\n"
  "  float4 v_uv_fog [[user(locn1)]];\n"
  "};\n"
  "struct VsUniforms { float4 u_viewport; };\n"
  "vertex VsOut vs_main(VsIn in [[stage_in]], constant VsUniforms &u [[buffer(0)]]) {\n"
  "  VsOut out;\n"
  "  float inv_q = in.in_pos.w > 1e-6f ? (1.0f / in.in_pos.w) : 1.0f;\n"
  "  float ndc_x = in.in_pos.x * u.u_viewport.x - 1.0f;\n"
  "  float ndc_y = 1.0f - in.in_pos.y * u.u_viewport.y;\n"
  "  out.position = float4(ndc_x * inv_q, ndc_y * inv_q, in.in_pos.z * inv_q, inv_q);\n"
  "  out.v_color = in.in_color;\n"
  "  out.v_uv_fog = in.in_uv_fog;\n"
  "  return out;\n"
  "}\n";

static const char sdl3_fs_msl[] =
  "#include <metal_stdlib>\n"
  "using namespace metal;\n"
  "struct FsIn {\n"
  "  float4 v_color [[user(locn0)]];\n"
  "  float4 v_uv_fog [[user(locn1)]];\n"
  "};\n"
  "struct FsUniforms { float4 u_params0; float4 u_params1; float4 u_fog_color; };\n"
  "fragment float4 fs_main(FsIn in [[stage_in]], texture2d<float> u_tex [[texture(0)]],\n"
  "                        sampler u_samp [[sampler(0)]], constant FsUniforms &u [[buffer(0)]]) {\n"
  "  float4 col = in.v_color;\n"
  "  if (u.u_params0.x > 0.5f) {\n"
  "    float4 tex = u_tex.sample(u_samp, in.v_uv_fog.xy);\n"
  "    if (u.u_params0.y > 0.5f) col = float4(tex.rgb, col.a * tex.a);\n"
  "    else col = col * tex;\n"
  "  }\n"
  "  int afunc = int(u.u_params0.w + 0.5f);\n"
  "  int qa = int(clamp(col.a, 0.0f, 1.0f) * 255.0f + 0.5f);\n"
  "  int qref = int(clamp(u.u_params1.x, 0.0f, 1.0f) * 255.0f + 0.5f);\n"
  "  bool pass = true;\n"
  "  if (afunc == 1) pass = false;\n"
  "  else if (afunc == 2) pass = (qa < qref);\n"
  "  else if (afunc == 3) pass = (qa <= qref);\n"
  "  else if (afunc == 4) pass = (qa == qref);\n"
  "  else if (afunc == 5) pass = (qa >= qref);\n"
  "  else if (afunc == 6) pass = (qa > qref);\n"
  "  else if (afunc == 7) pass = (qa != qref);\n"
  "  if (!pass) discard_fragment();\n"
  "  if (u.u_params0.z > 0.5f) {\n"
  "    float f = clamp(in.v_uv_fog.z, 0.0f, 1.0f);\n"
  "    col.rgb = mix(u.u_fog_color.rgb, col.rgb, f);\n"
  "  }\n"
  "  return col;\n"
  "}\n";

static void set_msg(char *err, size_t err_size, const char *msg) {
  if (!err || err_size == 0u) return;
  snprintf(err, err_size, "%s", msg ? msg : "SDL3 GPU error");
}

static int validate_spirv_stream(const uint32_t *words, size_t word_count, int expect_fragment,
                                 char *err, size_t err_size) {
  if (!words || word_count < 5u) {
    set_msg(err, err_size, "SPIR-V binary too short");
    return 0;
  }
  if (words[0] != 0x07230203u || words[1] < 0x00010000u || words[3] < 2u) {
    set_msg(err, err_size, "invalid SPIR-V header");
    return 0;
  }
  size_t pos = 5u;
  int has_entry = 0;
  int has_exec_mode = 0;
  while (pos < word_count) {
    uint32_t hdr = words[pos];
    uint32_t wc = hdr >> 16;
    uint32_t op = hdr & 0xFFFFu;
    if (wc == 0u || pos + wc > word_count) {
      if (err && err_size) snprintf(err, err_size, "truncated SPIR-V instruction at word %zu", pos);
      return 0;
    }
    if (op == 15u && wc >= 4u) {
      uint32_t exec_model = words[pos + 1u];
      if ((expect_fragment && exec_model == 4u) || (!expect_fragment && exec_model == 0u)) {
        has_entry = 1;
      }
    }
    if (op == 16u && wc >= 3u) has_exec_mode = 1;
    pos += wc;
  }
  if (!has_entry || (expect_fragment && !has_exec_mode)) {
    set_msg(err, err_size, "missing SPIR-V entrypoint or fragment execution mode");
    return 0;
  }
  return 1;
}

int dp_gpu_sdl3_validate_shaders(char *err, size_t err_size) {
  if (!validate_spirv_stream(sdl3_vs_spirv, sizeof(sdl3_vs_spirv) / 4u, 0, err, err_size)) return 0;
  if (!validate_spirv_stream(sdl3_fs_spirv, sizeof(sdl3_fs_spirv) / 4u, 1, err, err_size)) return 0;
  if (!strstr(sdl3_vs_msl, "vs_main") || !strstr(sdl3_fs_msl, "fs_main") ||
      !strstr(sdl3_vs_msl, "[[stage_in]]") || !strstr(sdl3_fs_msl, "discard_fragment")) {
    set_msg(err, err_size, "invalid MSL shader template");
    return 0;
  }
  return 1;
}

typedef struct sdl3_pipe_key {
  uint8_t is_lines;
  uint8_t depth_func;
  uint8_t depth_write;
  uint8_t blend_mode;
} sdl3_pipe_key;

typedef struct sdl3_pipe_entry {
  sdl3_pipe_key key;
  SDL_GPUGraphicsPipeline *pipeline;
} sdl3_pipe_entry;

#define SDL3_TEX_CACHE_INIT_CAP 512u
#define SDL3_TEX_CACHE_INIT_MAX 256u
#define SDL3_TEX_CACHE_HARD_MAX 4096u

typedef struct sdl3_tex_entry {
  uint32_t id;
  int width;
  int height;
  uint64_t content_hash;
  uint64_t last_frame;
  SDL_GPUTexture *texture;
  uint8_t occupied;
} sdl3_tex_entry;

typedef struct sdl3_tex_upload {
  SDL_GPUTexture *texture;
  const uint32_t *rgba;
  uint32_t width;
  uint32_t height;
  uint32_t xfer_offset;
  uint32_t byte_size;
} sdl3_tex_upload;

typedef struct sdl3_expanded_draw {
  dp_gpu_state state;
  dp_gpu_topology topo;
  uint32_t first_vert;
  uint32_t vert_count;
} sdl3_expanded_draw;

typedef struct sdl3_gpu_impl {
  SDL_GPUDevice *device;
  int owns_device;
  SDL_GPUShader *vs;
  SDL_GPUShader *fs;
  SDL_GPUSampler *samplers[2][2][2]; /* [filter][wrap_u][wrap_v] */
  SDL_GPUTexture *white_tex;
  SDL_GPUTextureFormat depth_fmt;

  SDL_GPUTexture *color_target;
  SDL_GPUTexture *depth_target;
  SDL_GPUTransferBuffer *download_xfer[2];
  SDL_GPUFence *download_fence[2];
  int download_pending[2];
  int download_slot;
  int target_w;
  int target_h;
  int has_rendered;
  uint64_t readback_count;

  SDL_GPUBuffer *vertex_buf;
  SDL_GPUTransferBuffer *vertex_xfer;
  uint32_t vertex_cap_bytes;

  SDL_GPUTransferBuffer *tex_upload_xfer;
  uint32_t tex_upload_cap_bytes;
  sdl3_tex_upload *tex_uploads;
  uint32_t tex_uploads_cap;

  sdl3_tex_entry *tex_table;
  uint32_t tex_table_cap;
  uint32_t tex_count;
  uint32_t tex_max_entries;
  uint64_t frame_counter;

  sdl3_pipe_entry *pipelines;
  uint32_t pipeline_count;
  uint32_t pipeline_cap;

  dp_gpu_vertex *expanded_verts;
  uint32_t expanded_cap;
  sdl3_expanded_draw *expanded_draws;
  uint32_t expanded_draw_cap;
} sdl3_gpu_impl;

static uint32_t sdl3_hash_u32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

static uint64_t sdl3_hash_rgba(const uint32_t *rgba, int width, int height) {
  uint64_t h = 14695981039346656037ull;
  size_t n = (size_t)width * (size_t)height;
  size_t i = 0u;
  for (; i + 1u < n; i += 2u) {
    uint64_t pair = (uint64_t)rgba[i] | ((uint64_t)rgba[i + 1u] << 32);
    h ^= pair;
    h *= 1099511628211ull;
  }
  if (i < n) {
    h ^= (uint64_t)rgba[i];
    h *= 1099511628211ull;
  }
  return h;
}

static uint32_t sdl3_expand_count(const dp_gpu_draw_call *draw, uint32_t src_vert_count) {
  if (!draw || draw->first_vertex >= src_vert_count) return 0u;
  uint32_t avail = src_vert_count - draw->first_vertex;
  uint32_t count = draw->vertex_count < avail ? draw->vertex_count : avail;
  switch (draw->state.topology) {
    case DP_GPU_TOPOLOGY_LINES: return (count / 2u) * 2u;
    case DP_GPU_TOPOLOGY_LINE_STRIP: return count >= 2u ? (count - 1u) * 2u : 0u;
    case DP_GPU_TOPOLOGY_POINTS: return count * 6u;
    case DP_GPU_TOPOLOGY_SPRITES: return (count / 2u) * 6u;
    case DP_GPU_TOPOLOGY_TRIANGLES: return (count / 3u) * 3u;
    case DP_GPU_TOPOLOGY_TRIANGLE_STRIP:
    case DP_GPU_TOPOLOGY_TRIANGLE_FAN: return count >= 3u ? (count - 2u) * 3u : 0u;
    default: return 0u;
  }
}

static void set_sdl3_err(char *err, size_t err_size, const char *prefix) {
  if (!err || err_size == 0u) return;
  const char *sdl = SDL_GetError();
  if (sdl && sdl[0]) snprintf(err, err_size, "%s: %s", prefix, sdl);
  else snprintf(err, err_size, "%s", prefix);
}

static SDL_GPUTextureFormat pick_depth_format(SDL_GPUDevice *dev) {
  static const SDL_GPUTextureFormat cands[] = {
    SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
    SDL_GPU_TEXTUREFORMAT_D24_UNORM,
    SDL_GPU_TEXTUREFORMAT_D16_UNORM,
  };
  for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
    if (SDL_GPUTextureSupportsFormat(dev, cands[i], SDL_GPU_TEXTURETYPE_2D,
                                     SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
      return cands[i];
    }
  }
  return SDL_GPU_TEXTUREFORMAT_D16_UNORM;
}

static SDL_GPUCompareOp map_compare_op(dp_gpu_depth_func f) {
  switch (f) {
    case DP_GPU_DEPTH_GEQUAL: return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    case DP_GPU_DEPTH_GREATER: return SDL_GPU_COMPAREOP_GREATER;
    case DP_GPU_DEPTH_LEQUAL: return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    case DP_GPU_DEPTH_LESS: return SDL_GPU_COMPAREOP_LESS;
    case DP_GPU_DEPTH_ALWAYS:
    case DP_GPU_DEPTH_OFF:
    default: return SDL_GPU_COMPAREOP_ALWAYS;
  }
}

static SDL_GPUGraphicsPipeline *get_pipeline(sdl3_gpu_impl *g, const sdl3_pipe_key *key,
                                             char *err, size_t err_size) {
  for (uint32_t i = 0u; i < g->pipeline_count; i++) {
    if (memcmp(&g->pipelines[i].key, key, sizeof *key) == 0) {
      return g->pipelines[i].pipeline;
    }
  }
  if (g->pipeline_count >= g->pipeline_cap) {
    uint32_t ncap = g->pipeline_cap ? g->pipeline_cap * 2u : 16u;
    sdl3_pipe_entry *np = (sdl3_pipe_entry *)realloc(g->pipelines, (size_t)ncap * sizeof(*np));
    if (!np) {
      set_sdl3_err(err, err_size, "out of memory growing SDL3 pipeline cache");
      return NULL;
    }
    g->pipelines = np;
    g->pipeline_cap = ncap;
  }

  SDL_GPUVertexBufferDescription vbd;
  memset(&vbd, 0, sizeof vbd);
  vbd.slot = 0u;
  vbd.pitch = (Uint32)sizeof(dp_gpu_vertex);
  vbd.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

  SDL_GPUVertexAttribute attrs[3];
  memset(attrs, 0, sizeof attrs);
  attrs[0].location = 0u;
  attrs[0].buffer_slot = 0u;
  attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
  attrs[0].offset = (Uint32)offsetof(dp_gpu_vertex, x);

  attrs[1].location = 1u;
  attrs[1].buffer_slot = 0u;
  attrs[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
  attrs[1].offset = (Uint32)offsetof(dp_gpu_vertex, r);

  attrs[2].location = 2u;
  attrs[2].buffer_slot = 0u;
  attrs[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
  attrs[2].offset = (Uint32)offsetof(dp_gpu_vertex, u);

  SDL_GPUColorTargetDescription ct;
  memset(&ct, 0, sizeof ct);
  ct.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  if (key->blend_mode == DP_GPU_BLEND_ADDITIVE) {
    ct.blend_state.enable_blend = true;
    ct.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    ct.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    ct.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    ct.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    ct.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    ct.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  } else if (key->blend_mode == DP_GPU_BLEND_SUBTRACTIVE) {
    ct.blend_state.enable_blend = true;
    ct.blend_state.color_blend_op = SDL_GPU_BLENDOP_REVERSE_SUBTRACT;
    ct.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    ct.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    ct.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    ct.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    ct.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  } else if (key->blend_mode == DP_GPU_BLEND_ALPHA || key->blend_mode == DP_GPU_BLEND_GENERAL) {
    ct.blend_state.enable_blend = true;
    ct.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    ct.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    ct.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    ct.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    ct.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    ct.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  }

  SDL_GPUGraphicsPipelineCreateInfo info;
  memset(&info, 0, sizeof info);
  info.vertex_shader = g->vs;
  info.fragment_shader = g->fs;
  info.vertex_input_state.vertex_buffer_descriptions = &vbd;
  info.vertex_input_state.num_vertex_buffers = 1u;
  info.vertex_input_state.vertex_attributes = attrs;
  info.vertex_input_state.num_vertex_attributes = 3u;
  info.primitive_type = key->is_lines ? SDL_GPU_PRIMITIVETYPE_LINELIST : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
  info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
  info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
  info.depth_stencil_state.enable_depth_test = (key->depth_func != DP_GPU_DEPTH_OFF);
  info.depth_stencil_state.enable_depth_write = (key->depth_func != DP_GPU_DEPTH_OFF && key->depth_write);
  info.depth_stencil_state.compare_op = map_compare_op((dp_gpu_depth_func)key->depth_func);
  info.target_info.color_target_descriptions = &ct;
  info.target_info.num_color_targets = 1u;
  info.target_info.has_depth_stencil_target = true;
  info.target_info.depth_stencil_format = g->depth_fmt;

  SDL_GPUGraphicsPipeline *pipe = SDL_CreateGPUGraphicsPipeline(g->device, &info);
  if (!pipe) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUGraphicsPipeline failed");
    return NULL;
  }
  g->pipelines[g->pipeline_count].key = *key;
  g->pipelines[g->pipeline_count].pipeline = pipe;
  g->pipeline_count++;
  return pipe;
}

static void drain_async_fences(sdl3_gpu_impl *g) {
  if (!g || !g->device) return;
  for (int i = 0; i < 2; i++) {
    if (g->download_fence[i]) {
      SDL_WaitForGPUFences(g->device, true, &g->download_fence[i], 1u);
      SDL_ReleaseGPUFence(g->device, g->download_fence[i]);
      g->download_fence[i] = NULL;
    }
    g->download_pending[i] = 0;
  }
}

static void release_targets(sdl3_gpu_impl *g) {
  drain_async_fences(g);
  if (g->color_target) {
    SDL_ReleaseGPUTexture(g->device, g->color_target);
    g->color_target = NULL;
  }
  if (g->depth_target) {
    SDL_ReleaseGPUTexture(g->device, g->depth_target);
    g->depth_target = NULL;
  }
  for (int i = 0; i < 2; i++) {
    if (g->download_xfer[i]) {
      SDL_ReleaseGPUTransferBuffer(g->device, g->download_xfer[i]);
      g->download_xfer[i] = NULL;
    }
  }
  g->download_slot = 0;
  g->target_w = 0;
  g->target_h = 0;
  g->has_rendered = 0;
}

static int ensure_download_xfers(sdl3_gpu_impl *g, int w, int h, int count, char *err, size_t err_size) {
  if (count < 1) count = 1;
  if (count > 2) count = 2;
  Uint32 need_bytes = (Uint32)((size_t)w * (size_t)h * 4u);
  for (int i = 0; i < count; i++) {
    if (g->download_xfer[i]) continue;
    SDL_GPUTransferBufferCreateInfo xi;
    memset(&xi, 0, sizeof xi);
    xi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    xi.size = need_bytes;
    g->download_xfer[i] = SDL_CreateGPUTransferBuffer(g->device, &xi);
    if (!g->download_xfer[i]) {
      set_sdl3_err(err, err_size, "SDL_CreateGPUTransferBuffer download failed");
      return 0;
    }
  }
  return 1;
}

static int ensure_targets(sdl3_gpu_impl *g, int w, int h, char *err, size_t err_size) {
  if (g->color_target && g->depth_target && g->target_w == w && g->target_h == h) {
    return 1;
  }
  release_targets(g);

  SDL_GPUTextureCreateInfo ci;
  memset(&ci, 0, sizeof ci);
  ci.type = SDL_GPU_TEXTURETYPE_2D;
  ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  ci.width = (Uint32)w;
  ci.height = (Uint32)h;
  ci.layer_count_or_depth = 1u;
  ci.num_levels = 1u;
  ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
  g->color_target = SDL_CreateGPUTexture(g->device, &ci);
  if (!g->color_target) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUTexture color target failed");
    release_targets(g);
    return 0;
  }

  SDL_GPUTextureCreateInfo di;
  memset(&di, 0, sizeof di);
  di.type = SDL_GPU_TEXTURETYPE_2D;
  di.format = g->depth_fmt;
  di.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
  di.width = (Uint32)w;
  di.height = (Uint32)h;
  di.layer_count_or_depth = 1u;
  di.num_levels = 1u;
  di.sample_count = SDL_GPU_SAMPLECOUNT_1;
  g->depth_target = SDL_CreateGPUTexture(g->device, &di);
  if (!g->depth_target) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUTexture depth target failed");
    release_targets(g);
    return 0;
  }

  g->target_w = w;
  g->target_h = h;
  return 1;
}

static int ensure_vertex_buf(sdl3_gpu_impl *g, uint32_t needed_bytes, char *err, size_t err_size) {
  if (needed_bytes == 0u) needed_bytes = (uint32_t)sizeof(dp_gpu_vertex);
  if (needed_bytes <= g->vertex_cap_bytes && g->vertex_buf && g->vertex_xfer) return 1;

  uint32_t new_cap = g->vertex_cap_bytes ? g->vertex_cap_bytes : 4096u;
  while (new_cap < needed_bytes) {
    if (new_cap > (1u << 28)) { new_cap = needed_bytes; break; }
    new_cap *= 2u;
  }
  if (g->vertex_buf) { SDL_ReleaseGPUBuffer(g->device, g->vertex_buf); g->vertex_buf = NULL; }
  if (g->vertex_xfer) { SDL_ReleaseGPUTransferBuffer(g->device, g->vertex_xfer); g->vertex_xfer = NULL; }
  g->vertex_cap_bytes = 0u;

  SDL_GPUBufferCreateInfo bi;
  memset(&bi, 0, sizeof bi);
  bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
  bi.size = new_cap;
  g->vertex_buf = SDL_CreateGPUBuffer(g->device, &bi);
  if (!g->vertex_buf) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUBuffer failed");
    return 0;
  }

  SDL_GPUTransferBufferCreateInfo xi;
  memset(&xi, 0, sizeof xi);
  xi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  xi.size = new_cap;
  g->vertex_xfer = SDL_CreateGPUTransferBuffer(g->device, &xi);
  if (!g->vertex_xfer) {
    SDL_ReleaseGPUBuffer(g->device, g->vertex_buf);
    g->vertex_buf = NULL;
    set_sdl3_err(err, err_size, "SDL_CreateGPUTransferBuffer vertex failed");
    return 0;
  }

  g->vertex_cap_bytes = new_cap;
  return 1;
}

static int ensure_tex_upload_xfer(sdl3_gpu_impl *g, uint32_t needed_bytes, char *err, size_t err_size) {
  if (needed_bytes == 0u) return 1;
  if (needed_bytes <= g->tex_upload_cap_bytes && g->tex_upload_xfer) return 1;
  uint32_t new_cap = g->tex_upload_cap_bytes ? g->tex_upload_cap_bytes : 65536u;
  while (new_cap < needed_bytes) {
    if (new_cap > (1u << 28)) { new_cap = needed_bytes; break; }
    new_cap *= 2u;
  }
  if (g->tex_upload_xfer) {
    SDL_ReleaseGPUTransferBuffer(g->device, g->tex_upload_xfer);
    g->tex_upload_xfer = NULL;
  }
  g->tex_upload_cap_bytes = 0u;
  SDL_GPUTransferBufferCreateInfo xi;
  memset(&xi, 0, sizeof xi);
  xi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  xi.size = new_cap;
  g->tex_upload_xfer = SDL_CreateGPUTransferBuffer(g->device, &xi);
  if (!g->tex_upload_xfer) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUTransferBuffer texture staging failed");
    return 0;
  }
  g->tex_upload_cap_bytes = new_cap;
  return 1;
}

static int sdl3_tex_table_ensure(sdl3_gpu_impl *g, uint32_t min_cap) {
  if (g->tex_table && g->tex_table_cap >= min_cap) return 1;
  uint32_t ncap = g->tex_table_cap ? g->tex_table_cap : SDL3_TEX_CACHE_INIT_CAP;
  while (ncap < min_cap) ncap *= 2u;
  sdl3_tex_entry *nt = (sdl3_tex_entry *)calloc(ncap, sizeof(*nt));
  if (!nt) return 0;
  uint32_t nmask = ncap - 1u;
  if (g->tex_table) {
    for (uint32_t i = 0u; i < g->tex_table_cap; i++) {
      if (!g->tex_table[i].occupied) continue;
      uint32_t pos = sdl3_hash_u32(g->tex_table[i].id) & nmask;
      while (nt[pos].occupied) pos = (pos + 1u) & nmask;
      nt[pos] = g->tex_table[i];
    }
    free(g->tex_table);
  }
  g->tex_table = nt;
  g->tex_table_cap = ncap;
  if (g->tex_max_entries == 0u) g->tex_max_entries = SDL3_TEX_CACHE_INIT_MAX;
  return 1;
}

static sdl3_tex_entry *sdl3_tex_find(sdl3_gpu_impl *g, uint32_t id, uint32_t *out_slot) {
  if (!g->tex_table || g->tex_table_cap == 0u) return NULL;
  uint32_t mask = g->tex_table_cap - 1u;
  uint32_t pos = sdl3_hash_u32(id) & mask;
  for (uint32_t probe = 0u; probe < g->tex_table_cap; probe++) {
    sdl3_tex_entry *e = &g->tex_table[pos];
    if (!e->occupied) {
      if (out_slot) *out_slot = pos;
      return NULL;
    }
    if (e->id == id) {
      if (out_slot) *out_slot = pos;
      return e;
    }
    pos = (pos + 1u) & mask;
  }
  return NULL;
}

static void sdl3_tex_remove_slot(sdl3_gpu_impl *g, uint32_t idx) {
  uint32_t mask = g->tex_table_cap - 1u;
  if (g->tex_table[idx].texture) {
    SDL_ReleaseGPUTexture(g->device, g->tex_table[idx].texture);
  }
  g->tex_table[idx].occupied = 0u;
  g->tex_table[idx].texture = NULL;
  g->tex_count--;

  uint32_t empty = idx;
  uint32_t cur = (idx + 1u) & mask;
  while (g->tex_table[cur].occupied) {
    uint32_t home = sdl3_hash_u32(g->tex_table[cur].id) & mask;
    uint32_t dist_cur = (cur - home) & mask;
    uint32_t dist_empty = (empty - home) & mask;
    if (dist_empty < dist_cur) {
      g->tex_table[empty] = g->tex_table[cur];
      g->tex_table[cur].occupied = 0u;
      g->tex_table[cur].texture = NULL;
      empty = cur;
    }
    cur = (cur + 1u) & mask;
  }
}

static int sdl3_tex_evict_lru(sdl3_gpu_impl *g) {
  if (!g->tex_table || g->tex_count == 0u) return 0;
  uint32_t best_slot = UINT32_MAX;
  uint64_t oldest = UINT64_MAX;
  for (uint32_t i = 0u; i < g->tex_table_cap; i++) {
    if (!g->tex_table[i].occupied) continue;
    if (g->tex_table[i].last_frame < g->frame_counter && g->tex_table[i].last_frame < oldest) {
      oldest = g->tex_table[i].last_frame;
      best_slot = i;
    }
  }
  if (best_slot == UINT32_MAX) return 0;
  sdl3_tex_remove_slot(g, best_slot);
  return 1;
}

static SDL_GPUTexture *sdl3_create_sampled_tex(SDL_GPUDevice *dev, int w, int h) {
  SDL_GPUTextureCreateInfo tci;
  memset(&tci, 0, sizeof tci);
  tci.type = SDL_GPU_TEXTURETYPE_2D;
  tci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  tci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  tci.width = (Uint32)w;
  tci.height = (Uint32)h;
  tci.layer_count_or_depth = 1u;
  tci.num_levels = 1u;
  tci.sample_count = SDL_GPU_SAMPLECOUNT_1;
  return SDL_CreateGPUTexture(dev, &tci);
}

int dp_gpu_sdl3_render_ex(
  dp_gpu_backend *self,
  const dp_gpu_frame *frame,
  int need_readback,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
) {
  if (!self || self->kind != DP_GPU_MODE_SDL3 || !self->impl || !frame || out_width <= 0 || out_height <= 0 ||
      (need_readback && !out_rgba)) {
    set_msg(err, err_size, "invalid arguments to SDL3 GPU 3D backend");
    return 0;
  }
  sdl3_gpu_impl *g = (sdl3_gpu_impl *)self->impl;
  int w = frame->width > 0 ? frame->width : out_width;
  int h = frame->height > 0 ? frame->height : out_height;
  if (w != out_width || h != out_height) {
    set_msg(err, err_size, "SDL3 GPU frame size mismatch");
    return 0;
  }
  if (!ensure_targets(g, w, h, err, err_size)) return 0;

  if (frame->draw_count > g->expanded_draw_cap) {
    sdl3_expanded_draw *nd = (sdl3_expanded_draw *)realloc(
      g->expanded_draws, (size_t)(frame->draw_count ? frame->draw_count : 1u) * sizeof(*nd)
    );
    if (!nd) {
      set_msg(err, err_size, "out of memory allocating SDL3 draw array");
      return 0;
    }
    g->expanded_draws = nd;
    g->expanded_draw_cap = frame->draw_count;
  }

  uint32_t total_verts = 0u;
  uint32_t ed_count = 0u;
  for (uint32_t di = 0u; di < frame->draw_count; di++) {
    const dp_gpu_draw_call *draw = &frame->draws[di];
    dp_gpu_topology topo = DP_GPU_TOPOLOGY_TRIANGLES;
    uint32_t n = sdl3_expand_count(draw, frame->vertex_count);
    if (n == 0u) continue;
    if (total_verts + n > g->expanded_cap) {
      uint32_t cap = g->expanded_cap ? g->expanded_cap : 256u;
      while (cap < total_verts + n) cap *= 2u;
      dp_gpu_vertex *nv = (dp_gpu_vertex *)realloc(g->expanded_verts, (size_t)cap * sizeof(*nv));
      if (!nv) {
        set_msg(err, err_size, "out of memory expanding SDL3 vertices");
        return 0;
      }
      g->expanded_verts = nv;
      g->expanded_cap = cap;
    }
    uint32_t wrote = dp_gpu_expand_draw(draw, frame->vertices, frame->vertex_count,
                                        g->expanded_verts + total_verts, g->expanded_cap - total_verts, &topo);
    if (wrote == 0u) continue;
    g->expanded_draws[ed_count].state = draw->state;
    g->expanded_draws[ed_count].topo = topo;
    g->expanded_draws[ed_count].first_vert = total_verts;
    g->expanded_draws[ed_count].vert_count = wrote;
    ed_count++;
    total_verts += wrote;
  }

  uint32_t vbytes = total_verts * (uint32_t)sizeof(dp_gpu_vertex);
  if (total_verts > 0u) {
    if (!ensure_vertex_buf(g, vbytes, err, err_size)) return 0;
    void *mapped = SDL_MapGPUTransferBuffer(g->device, g->vertex_xfer, true);
    if (!mapped) {
      set_sdl3_err(err, err_size, "SDL_MapGPUTransferBuffer vertex failed");
      return 0;
    }
    memcpy(mapped, g->expanded_verts, vbytes);
    SDL_UnmapGPUTransferBuffer(g->device, g->vertex_xfer);
  }

  /* Persistent LRU texture cache with O(1) lookup and single reusable staging upload buffer. */
  g->frame_counter++;
  uint32_t upload_count = 0u;
  uint32_t total_upload_bytes = 0u;
  uint32_t tex_count = frame->texture_count;
  if (tex_count > 0u && frame->textures) {
    if (!sdl3_tex_table_ensure(g, SDL3_TEX_CACHE_INIT_CAP)) {
      set_msg(err, err_size, "out of memory allocating SDL3 texture cache");
      return 0;
    }
    if (tex_count > g->tex_uploads_cap) {
      sdl3_tex_upload *nu = (sdl3_tex_upload *)realloc(g->tex_uploads, (size_t)tex_count * sizeof(*nu));
      if (!nu) {
        set_msg(err, err_size, "out of memory allocating SDL3 texture upload queue");
        return 0;
      }
      g->tex_uploads = nu;
      g->tex_uploads_cap = tex_count;
    }
    for (uint32_t i = 0u; i < tex_count; i++) {
      const dp_gpu_texture_desc *td = &frame->textures[i];
      if (!td->rgba || td->width <= 0 || td->height <= 0) continue;
      uint64_t h_px = sdl3_hash_rgba(td->rgba, td->width, td->height);
      uint32_t slot = 0u;
      sdl3_tex_entry *e = sdl3_tex_find(g, td->id, &slot);
      int need_upload = 0;
      if (e) {
        e->last_frame = g->frame_counter;
        if (e->width == td->width && e->height == td->height && e->content_hash == h_px && e->texture) {
          need_upload = 0;
        } else {
          if (e->width != td->width || e->height != td->height || !e->texture) {
            if (e->texture) SDL_ReleaseGPUTexture(g->device, e->texture);
            e->texture = sdl3_create_sampled_tex(g->device, td->width, td->height);
            e->width = td->width;
            e->height = td->height;
          }
          e->content_hash = h_px;
          need_upload = (e->texture != NULL);
        }
      } else {
        if (g->tex_count >= g->tex_max_entries) {
          if (!sdl3_tex_evict_lru(g)) {
            if (g->tex_max_entries < SDL3_TEX_CACHE_HARD_MAX) {
              g->tex_max_entries *= 2u;
              if (!sdl3_tex_table_ensure(g, g->tex_max_entries * 2u)) {
                set_msg(err, err_size, "out of memory growing SDL3 texture cache");
                return 0;
              }
            } else {
              for (uint32_t si = 0u; si < g->tex_table_cap; si++) {
                if (g->tex_table[si].occupied) { sdl3_tex_remove_slot(g, si); break; }
              }
            }
          }
          (void)sdl3_tex_find(g, td->id, &slot);
        } else if ((g->tex_count + 1u) * 2u >= g->tex_table_cap) {
          if (!sdl3_tex_table_ensure(g, g->tex_table_cap * 2u)) {
            set_msg(err, err_size, "out of memory resizing SDL3 texture cache");
            return 0;
          }
          (void)sdl3_tex_find(g, td->id, &slot);
        }
        SDL_GPUTexture *ntex = sdl3_create_sampled_tex(g->device, td->width, td->height);
        if (!ntex) continue;
        e = &g->tex_table[slot];
        e->id = td->id;
        e->width = td->width;
        e->height = td->height;
        e->content_hash = h_px;
        e->last_frame = g->frame_counter;
        e->texture = ntex;
        e->occupied = 1u;
        g->tex_count++;
        need_upload = 1;
      }
      if (need_upload && e->texture) {
        uint32_t sz = (uint32_t)((size_t)td->width * (size_t)td->height * 4u);
        uint32_t off = (total_upload_bytes + 15u) & ~15u;
        g->tex_uploads[upload_count].texture = e->texture;
        g->tex_uploads[upload_count].rgba = td->rgba;
        g->tex_uploads[upload_count].width = (uint32_t)td->width;
        g->tex_uploads[upload_count].height = (uint32_t)td->height;
        g->tex_uploads[upload_count].xfer_offset = off;
        g->tex_uploads[upload_count].byte_size = sz;
        upload_count++;
        total_upload_bytes = off + sz;
      }
    }

    if (upload_count > 0u) {
      if (!ensure_tex_upload_xfer(g, total_upload_bytes, err, err_size)) return 0;
      uint8_t *tm = (uint8_t *)SDL_MapGPUTransferBuffer(g->device, g->tex_upload_xfer, true);
      if (!tm) {
        set_sdl3_err(err, err_size, "SDL_MapGPUTransferBuffer texture staging failed");
        return 0;
      }
      for (uint32_t i = 0u; i < upload_count; i++) {
        memcpy(tm + g->tex_uploads[i].xfer_offset, g->tex_uploads[i].rgba, g->tex_uploads[i].byte_size);
      }
      SDL_UnmapGPUTransferBuffer(g->device, g->tex_upload_xfer);
    }
  }

  SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(g->device);
  if (!cmd) {
    set_sdl3_err(err, err_size, "SDL_AcquireGPUCommandBuffer failed");
    return 0;
  }

  if (total_verts > 0u || upload_count > 0u) {
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
    if (!cp) {
      set_sdl3_err(err, err_size, "SDL_BeginGPUCopyPass failed");
      SDL_CancelGPUCommandBuffer(cmd);
      return 0;
    }
    if (total_verts > 0u) {
      SDL_GPUTransferBufferLocation src;
      memset(&src, 0, sizeof src);
      src.transfer_buffer = g->vertex_xfer;
      SDL_GPUBufferRegion dst;
      memset(&dst, 0, sizeof dst);
      dst.buffer = g->vertex_buf;
      dst.size = vbytes;
      SDL_UploadToGPUBuffer(cp, &src, &dst, true);
    }
    for (uint32_t i = 0u; i < upload_count; i++) {
      const sdl3_tex_upload *u = &g->tex_uploads[i];
      SDL_GPUTextureTransferInfo tsrc;
      memset(&tsrc, 0, sizeof tsrc);
      tsrc.transfer_buffer = g->tex_upload_xfer;
      tsrc.offset = u->xfer_offset;
      tsrc.pixels_per_row = u->width;
      tsrc.rows_per_layer = u->height;
      SDL_GPUTextureRegion tdst;
      memset(&tdst, 0, sizeof tdst);
      tdst.texture = u->texture;
      tdst.w = u->width;
      tdst.h = u->height;
      tdst.d = 1u;
      SDL_UploadToGPUTexture(cp, &tsrc, &tdst, false);
    }
    SDL_EndGPUCopyPass(cp);
  }

  SDL_GPUColorTargetInfo ct_info;
  memset(&ct_info, 0, sizeof ct_info);
  ct_info.texture = g->color_target;
  ct_info.load_op = (frame->clear_flags & DP_GPU_CLEAR_COLOR) ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
  ct_info.store_op = SDL_GPU_STOREOP_STORE;
  ct_info.clear_color.r = (float)(frame->clear_rgba & 0xFFu) / 255.0f;
  ct_info.clear_color.g = (float)((frame->clear_rgba >> 8) & 0xFFu) / 255.0f;
  ct_info.clear_color.b = (float)((frame->clear_rgba >> 16) & 0xFFu) / 255.0f;
  ct_info.clear_color.a = (float)((frame->clear_rgba >> 24) & 0xFFu) / 255.0f;

  SDL_GPUDepthStencilTargetInfo dt_info;
  memset(&dt_info, 0, sizeof dt_info);
  dt_info.texture = g->depth_target;
  dt_info.load_op = (frame->clear_flags & DP_GPU_CLEAR_DEPTH) ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
  dt_info.store_op = SDL_GPU_STOREOP_STORE;
  dt_info.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
  dt_info.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
  dt_info.clear_depth = frame->clear_depth;

  SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cmd, &ct_info, 1u, &dt_info);
  if (!rp) {
    set_sdl3_err(err, err_size, "SDL_BeginGPURenderPass failed");
    SDL_CancelGPUCommandBuffer(cmd);
    return 0;
  }

  SDL_GPUViewport vp;
  memset(&vp, 0, sizeof vp);
  vp.x = 0.0f;
  vp.y = 0.0f;
  vp.w = (float)w;
  vp.h = (float)h;
  vp.min_depth = 0.0f;
  vp.max_depth = 1.0f;
  SDL_SetGPUViewport(rp, &vp);

  float vs_uni[4] = { 2.0f / (float)w, 2.0f / (float)h, 0.0f, 0.0f };
  SDL_PushGPUVertexUniformData(cmd, 0u, vs_uni, (Uint32)sizeof(vs_uni));

  /* Bind the shared vertex buffer once per render pass instead of per draw call. */
  if (g->vertex_buf && total_verts > 0u) {
    SDL_GPUBufferBinding vbind;
    memset(&vbind, 0, sizeof vbind);
    vbind.buffer = g->vertex_buf;
    vbind.offset = 0u;
    SDL_BindGPUVertexBuffers(rp, 0u, &vbind, 1u);
  }

  SDL_GPUGraphicsPipeline *bound_pipe = NULL;
  SDL_Rect last_sc = { -1, -1, -1, -1 };
  SDL_GPUTexture *bound_tex = NULL;
  SDL_GPUSampler *bound_samp = NULL;

  for (uint32_t i = 0u; i < ed_count; i++) {
    const sdl3_expanded_draw *ed = &g->expanded_draws[i];
    const dp_gpu_state *st = &ed->state;

    SDL_Rect sc;
    if (st->scissor_enable) {
      int x0 = st->scissor_x < 0 ? 0 : st->scissor_x;
      int y0 = st->scissor_y < 0 ? 0 : st->scissor_y;
      int x1 = st->scissor_x + st->scissor_w;
      int y1 = st->scissor_y + st->scissor_h;
      if (x1 > w) x1 = w;
      if (y1 > h) y1 = h;
      if (x1 <= x0 || y1 <= y0) continue;
      sc.x = x0;
      sc.y = y0;
      sc.w = x1 - x0;
      sc.h = y1 - y0;
    } else {
      sc.x = 0;
      sc.y = 0;
      sc.w = w;
      sc.h = h;
    }
    if (sc.x != last_sc.x || sc.y != last_sc.y || sc.w != last_sc.w || sc.h != last_sc.h) {
      SDL_SetGPUScissor(rp, &sc);
      last_sc = sc;
    }

    sdl3_pipe_key key;
    memset(&key, 0, sizeof key);
    key.is_lines = (ed->topo == DP_GPU_TOPOLOGY_LINES) ? 1u : 0u;
    key.depth_func = (uint8_t)st->depth_func;
    key.depth_write = st->depth_write ? 1u : 0u;
    key.blend_mode = (uint8_t)st->blend_mode;
    SDL_GPUGraphicsPipeline *pipe = get_pipeline(g, &key, err, err_size);
    if (!pipe) {
      SDL_EndGPURenderPass(rp);
      SDL_CancelGPUCommandBuffer(cmd);
      return 0;
    }
    if (pipe != bound_pipe) {
      SDL_BindGPUGraphicsPipeline(rp, pipe);
      bound_pipe = pipe;
    }

    float fs_uni[12] = {
      st->textured ? 1.0f : 0.0f,
      st->tex_func == DP_GPU_TEX_DECAL ? 1.0f : 0.0f,
      st->fog_enable ? 1.0f : 0.0f,
      (float)st->alpha_func,
      st->alpha_ref, 0.0f, 0.0f, 0.0f,
      (float)(st->fog_rgba & 0xFFu) / 255.0f,
      (float)((st->fog_rgba >> 8) & 0xFFu) / 255.0f,
      (float)((st->fog_rgba >> 16) & 0xFFu) / 255.0f,
      (float)((st->fog_rgba >> 24) & 0xFFu) / 255.0f,
    };
    SDL_PushGPUFragmentUniformData(cmd, 0u, fs_uni, (Uint32)sizeof(fs_uni));

    SDL_GPUTexture *tex_handle = g->white_tex;
    if (st->textured) {
      sdl3_tex_entry *te = sdl3_tex_find(g, st->texture_id, NULL);
      if (te && te->last_frame == g->frame_counter && te->texture) {
        tex_handle = te->texture;
      }
    }
    int fi = st->filter == DP_GPU_FILTER_LINEAR ? 1 : 0;
    int wu = st->wrap_u == DP_GPU_WRAP_CLAMP ? 1 : 0;
    int wv = st->wrap_v == DP_GPU_WRAP_CLAMP ? 1 : 0;
    SDL_GPUSampler *samp = g->samplers[fi][wu][wv];
    if (tex_handle != bound_tex || samp != bound_samp) {
      SDL_GPUTextureSamplerBinding sbind;
      memset(&sbind, 0, sizeof sbind);
      sbind.texture = tex_handle;
      sbind.sampler = samp;
      SDL_BindGPUFragmentSamplers(rp, 0u, &sbind, 1u);
      bound_tex = tex_handle;
      bound_samp = samp;
    }

    SDL_DrawGPUPrimitives(rp, ed->vert_count, 1u, ed->first_vert, 0u);
  }
  SDL_EndGPURenderPass(rp);

  if (!need_readback && !out_rgba) {
    /* Pure zero-readback GPU presentation path: skip download copy pass and blocking fence wait. */
    if (!SDL_SubmitGPUCommandBuffer(cmd)) {
      set_sdl3_err(err, err_size, "SDL_SubmitGPUCommandBuffer failed");
      return 0;
    }
    g->has_rendered = 1;
    return 1;
  }

  if (!need_readback && out_rgba) {
    /* Pipelined double-buffered async download for non-GPU-renderer fallbacks: avoids blocking
       on the current frame's fence while presenting the previously completed GPU frame. */
    if (!ensure_download_xfers(g, w, h, 2, err, err_size)) {
      SDL_CancelGPUCommandBuffer(cmd);
      return 0;
    }
    int cur = g->download_slot;
    int prev = cur ^ 1;
    if (g->download_pending[cur] && g->download_fence[cur]) {
      SDL_WaitForGPUFences(g->device, true, &g->download_fence[cur], 1u);
      SDL_ReleaseGPUFence(g->device, g->download_fence[cur]);
      g->download_fence[cur] = NULL;
      g->download_pending[cur] = 0;
    }

    SDL_GPUCopyPass *dl_pass = SDL_BeginGPUCopyPass(cmd);
    if (!dl_pass) {
      set_sdl3_err(err, err_size, "SDL_BeginGPUCopyPass async download failed");
      SDL_CancelGPUCommandBuffer(cmd);
      return 0;
    }
    SDL_GPUTextureRegion dl_src;
    memset(&dl_src, 0, sizeof dl_src);
    dl_src.texture = g->color_target;
    dl_src.w = (Uint32)w;
    dl_src.h = (Uint32)h;
    dl_src.d = 1u;
    SDL_GPUTextureTransferInfo dl_dst;
    memset(&dl_dst, 0, sizeof dl_dst);
    dl_dst.transfer_buffer = g->download_xfer[cur];
    dl_dst.pixels_per_row = (Uint32)w;
    dl_dst.rows_per_layer = (Uint32)h;
    SDL_DownloadFromGPUTexture(dl_pass, &dl_src, &dl_dst);
    SDL_EndGPUCopyPass(dl_pass);

    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!fence) {
      set_sdl3_err(err, err_size, "SDL_SubmitGPUCommandBufferAndAcquireFence failed");
      return 0;
    }
    g->download_fence[cur] = fence;
    g->download_pending[cur] = 1;
    g->has_rendered = 1;

    int read_slot = g->download_pending[prev] ? prev : cur;
    if (g->download_fence[read_slot]) {
      SDL_WaitForGPUFences(g->device, true, &g->download_fence[read_slot], 1u);
      SDL_ReleaseGPUFence(g->device, g->download_fence[read_slot]);
      g->download_fence[read_slot] = NULL;
    }
    g->download_pending[read_slot] = 0;
    void *dl_mapped = SDL_MapGPUTransferBuffer(g->device, g->download_xfer[read_slot], false);
    if (!dl_mapped) {
      set_sdl3_err(err, err_size, "SDL_MapGPUTransferBuffer async download failed");
      return 0;
    }
    memcpy(out_rgba, dl_mapped, (size_t)w * (size_t)h * 4u);
    SDL_UnmapGPUTransferBuffer(g->device, g->download_xfer[read_slot]);
    g->download_slot = prev;
    g->readback_count++;
    return 1;
  }

  /* Synchronous exact readback into out_rgba (--dump, pause capture, screenshot, headless tests). */
  drain_async_fences(g);
  if (!ensure_download_xfers(g, w, h, 1, err, err_size)) {
    SDL_CancelGPUCommandBuffer(cmd);
    return 0;
  }
  SDL_GPUCopyPass *dl_pass = SDL_BeginGPUCopyPass(cmd);
  if (!dl_pass) {
    set_sdl3_err(err, err_size, "SDL_BeginGPUCopyPass download failed");
    SDL_CancelGPUCommandBuffer(cmd);
    return 0;
  }
  SDL_GPUTextureRegion dl_src;
  memset(&dl_src, 0, sizeof dl_src);
  dl_src.texture = g->color_target;
  dl_src.w = (Uint32)w;
  dl_src.h = (Uint32)h;
  dl_src.d = 1u;
  SDL_GPUTextureTransferInfo dl_dst;
  memset(&dl_dst, 0, sizeof dl_dst);
  dl_dst.transfer_buffer = g->download_xfer[0];
  dl_dst.pixels_per_row = (Uint32)w;
  dl_dst.rows_per_layer = (Uint32)h;
  SDL_DownloadFromGPUTexture(dl_pass, &dl_src, &dl_dst);
  SDL_EndGPUCopyPass(dl_pass);

  SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
  if (!fence) {
    set_sdl3_err(err, err_size, "SDL_SubmitGPUCommandBufferAndAcquireFence failed");
    return 0;
  }
  SDL_WaitForGPUFences(g->device, true, &fence, 1u);
  SDL_ReleaseGPUFence(g->device, fence);
  g->has_rendered = 1;

  void *dl_mapped = SDL_MapGPUTransferBuffer(g->device, g->download_xfer[0], false);
  if (!dl_mapped) {
    set_sdl3_err(err, err_size, "SDL_MapGPUTransferBuffer download failed");
    return 0;
  }
  memcpy(out_rgba, dl_mapped, (size_t)w * (size_t)h * 4u);
  SDL_UnmapGPUTransferBuffer(g->device, g->download_xfer[0]);
  g->readback_count++;
  return 1;
}

static int sdl3_gpu_render(
  dp_gpu_backend *self,
  const dp_gpu_frame *frame,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
) {
  return dp_gpu_sdl3_render_ex(self, frame, 1, out_rgba, out_width, out_height, err, err_size);
}

void *dp_gpu_sdl3_color_texture(const dp_gpu_backend *backend, int *out_w, int *out_h) {
  if (!backend || backend->kind != DP_GPU_MODE_SDL3 || !backend->impl) return NULL;
  const sdl3_gpu_impl *g = (const sdl3_gpu_impl *)backend->impl;
  if (!g->has_rendered || !g->color_target) return NULL;
  if (out_w) *out_w = g->target_w;
  if (out_h) *out_h = g->target_h;
  return g->color_target;
}

int dp_gpu_sdl3_readback(
  dp_gpu_backend *backend,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
) {
  if (!backend || backend->kind != DP_GPU_MODE_SDL3 || !backend->impl || !out_rgba) {
    set_msg(err, err_size, "invalid arguments to SDL3 GPU readback");
    return 0;
  }
  sdl3_gpu_impl *g = (sdl3_gpu_impl *)backend->impl;
  if (!g->has_rendered || !g->color_target || out_width != g->target_w || out_height != g->target_h) {
    set_msg(err, err_size, "SDL3 GPU color target unavailable or size mismatch");
    return 0;
  }
  drain_async_fences(g);
  if (!ensure_download_xfers(g, g->target_w, g->target_h, 1, err, err_size)) return 0;

  SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(g->device);
  if (!cmd) {
    set_sdl3_err(err, err_size, "SDL_AcquireGPUCommandBuffer readback failed");
    return 0;
  }
  SDL_GPUCopyPass *dl_pass = SDL_BeginGPUCopyPass(cmd);
  if (!dl_pass) {
    set_sdl3_err(err, err_size, "SDL_BeginGPUCopyPass readback failed");
    SDL_CancelGPUCommandBuffer(cmd);
    return 0;
  }
  SDL_GPUTextureRegion dl_src;
  memset(&dl_src, 0, sizeof dl_src);
  dl_src.texture = g->color_target;
  dl_src.w = (Uint32)g->target_w;
  dl_src.h = (Uint32)g->target_h;
  dl_src.d = 1u;
  SDL_GPUTextureTransferInfo dl_dst;
  memset(&dl_dst, 0, sizeof dl_dst);
  dl_dst.transfer_buffer = g->download_xfer[0];
  dl_dst.pixels_per_row = (Uint32)g->target_w;
  dl_dst.rows_per_layer = (Uint32)g->target_h;
  SDL_DownloadFromGPUTexture(dl_pass, &dl_src, &dl_dst);
  SDL_EndGPUCopyPass(dl_pass);

  SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
  if (!fence) {
    set_sdl3_err(err, err_size, "SDL_SubmitGPUCommandBufferAndAcquireFence readback failed");
    return 0;
  }
  SDL_WaitForGPUFences(g->device, true, &fence, 1u);
  SDL_ReleaseGPUFence(g->device, fence);

  void *dl_mapped = SDL_MapGPUTransferBuffer(g->device, g->download_xfer[0], false);
  if (!dl_mapped) {
    set_sdl3_err(err, err_size, "SDL_MapGPUTransferBuffer readback failed");
    return 0;
  }
  memcpy(out_rgba, dl_mapped, (size_t)g->target_w * (size_t)g->target_h * 4u);
  SDL_UnmapGPUTransferBuffer(g->device, g->download_xfer[0]);
  g->readback_count++;
  return 1;
}

uint64_t dp_gpu_sdl3_readback_count(const dp_gpu_backend *backend) {
  if (!backend || backend->kind != DP_GPU_MODE_SDL3 || !backend->impl) return 0u;
  const sdl3_gpu_impl *g = (const sdl3_gpu_impl *)backend->impl;
  return g->readback_count;
}

static void sdl3_gpu_destroy(dp_gpu_backend *self) {
  if (!self) return;
  sdl3_gpu_impl *g = (sdl3_gpu_impl *)self->impl;
  if (g) {
    if (g->device) {
      if (g->tex_table) {
        for (uint32_t i = 0u; i < g->tex_table_cap; i++) {
          if (g->tex_table[i].occupied && g->tex_table[i].texture) {
            SDL_ReleaseGPUTexture(g->device, g->tex_table[i].texture);
          }
        }
      }
      if (g->tex_upload_xfer) SDL_ReleaseGPUTransferBuffer(g->device, g->tex_upload_xfer);
      for (uint32_t i = 0u; i < g->pipeline_count; i++) {
        if (g->pipelines[i].pipeline) SDL_ReleaseGPUGraphicsPipeline(g->device, g->pipelines[i].pipeline);
      }
      free(g->pipelines);
      release_targets(g);
      if (g->vertex_buf) SDL_ReleaseGPUBuffer(g->device, g->vertex_buf);
      if (g->vertex_xfer) SDL_ReleaseGPUTransferBuffer(g->device, g->vertex_xfer);
      if (g->white_tex) SDL_ReleaseGPUTexture(g->device, g->white_tex);
      for (int f = 0; f < 2; f++) {
        for (int u = 0; u < 2; u++) {
          for (int v = 0; v < 2; v++) {
            if (g->samplers[f][u][v]) SDL_ReleaseGPUSampler(g->device, g->samplers[f][u][v]);
          }
        }
      }
      if (g->vs) SDL_ReleaseGPUShader(g->device, g->vs);
      if (g->fs) SDL_ReleaseGPUShader(g->device, g->fs);
      if (g->owns_device) SDL_DestroyGPUDevice(g->device);
    }
    free(g->tex_table);
    free(g->tex_uploads);
    free(g->expanded_verts);
    free(g->expanded_draws);
    free(g);
  }
  free(self);
}

static dp_gpu_backend *sdl3_gpu_create_internal(SDL_GPUDevice *dev, int owns_device, char *err, size_t err_size) {
  SDL_GPUShaderFormat fmts = SDL_GetGPUShaderFormats(dev);
  SDL_GPUShaderCreateInfo vsi;
  SDL_GPUShaderCreateInfo fsi;
  memset(&vsi, 0, sizeof vsi);
  memset(&fsi, 0, sizeof fsi);
  vsi.stage = SDL_GPU_SHADERSTAGE_VERTEX;
  vsi.num_uniform_buffers = 1u;
  fsi.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
  fsi.num_samplers = 1u;
  fsi.num_uniform_buffers = 1u;

  if (fmts & SDL_GPU_SHADERFORMAT_SPIRV) {
    vsi.format = SDL_GPU_SHADERFORMAT_SPIRV;
    vsi.code = (const Uint8 *)sdl3_vs_spirv;
    vsi.code_size = sizeof(sdl3_vs_spirv);
    vsi.entrypoint = "main";

    fsi.format = SDL_GPU_SHADERFORMAT_SPIRV;
    fsi.code = (const Uint8 *)sdl3_fs_spirv;
    fsi.code_size = sizeof(sdl3_fs_spirv);
    fsi.entrypoint = "main";
  } else if (fmts & SDL_GPU_SHADERFORMAT_MSL) {
    vsi.format = SDL_GPU_SHADERFORMAT_MSL;
    vsi.code = (const Uint8 *)sdl3_vs_msl;
    vsi.code_size = sizeof(sdl3_vs_msl) - 1u;
    vsi.entrypoint = "vs_main";

    fsi.format = SDL_GPU_SHADERFORMAT_MSL;
    fsi.code = (const Uint8 *)sdl3_fs_msl;
    fsi.code_size = sizeof(sdl3_fs_msl) - 1u;
    fsi.entrypoint = "fs_main";
  } else {
    if (owns_device) SDL_DestroyGPUDevice(dev);
    set_msg(err, err_size, "SDL3 GPU device does not support SPIR-V or MSL shaders");
    return NULL;
  }

  dp_gpu_backend *b = (dp_gpu_backend *)calloc(1u, sizeof *b);
  sdl3_gpu_impl *g = (sdl3_gpu_impl *)calloc(1u, sizeof *g);
  if (!b || !g) {
    free(b);
    free(g);
    if (owns_device) SDL_DestroyGPUDevice(dev);
    set_msg(err, err_size, "out of memory creating SDL3 GPU backend");
    return NULL;
  }
  g->device = dev;
  g->owns_device = owns_device ? 1 : 0;
  g->depth_fmt = pick_depth_format(dev);

  g->vs = SDL_CreateGPUShader(dev, &vsi);
  if (!g->vs) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUShader vertex failed");
    goto fail;
  }
  g->fs = SDL_CreateGPUShader(dev, &fsi);
  if (!g->fs) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUShader fragment failed");
    goto fail;
  }

  for (int f = 0; f < 2; f++) {
    for (int u = 0; u < 2; u++) {
      for (int v = 0; v < 2; v++) {
        SDL_GPUSamplerCreateInfo sci;
        memset(&sci, 0, sizeof sci);
        sci.min_filter = f ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
        sci.mag_filter = f ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
        sci.mipmap_mode = f ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sci.address_mode_u = u ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE : SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        sci.address_mode_v = v ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE : SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        sci.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        g->samplers[f][u][v] = SDL_CreateGPUSampler(dev, &sci);
        if (!g->samplers[f][u][v]) {
          set_sdl3_err(err, err_size, "SDL_CreateGPUSampler failed");
          goto fail;
        }
      }
    }
  }

  SDL_GPUTextureCreateInfo wci;
  memset(&wci, 0, sizeof wci);
  wci.type = SDL_GPU_TEXTURETYPE_2D;
  wci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  wci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  wci.width = 1u;
  wci.height = 1u;
  wci.layer_count_or_depth = 1u;
  wci.num_levels = 1u;
  wci.sample_count = SDL_GPU_SAMPLECOUNT_1;
  g->white_tex = SDL_CreateGPUTexture(dev, &wci);
  if (!g->white_tex) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUTexture white fallback failed");
    goto fail;
  }

  /* Upload 1x1 white pixel */
  SDL_GPUTransferBufferCreateInfo wxi;
  memset(&wxi, 0, sizeof wxi);
  wxi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  wxi.size = 4u;
  SDL_GPUTransferBuffer *wx = SDL_CreateGPUTransferBuffer(dev, &wxi);
  if (wx) {
    void *wm = SDL_MapGPUTransferBuffer(dev, wx, false);
    if (wm) {
      uint32_t white = 0xFFFFFFFFu;
      memcpy(wm, &white, sizeof white);
      SDL_UnmapGPUTransferBuffer(dev, wx);
      SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev);
      if (cmd) {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        if (cp) {
          SDL_GPUTextureTransferInfo tsrc;
          memset(&tsrc, 0, sizeof tsrc);
          tsrc.transfer_buffer = wx;
          tsrc.pixels_per_row = 1u;
          tsrc.rows_per_layer = 1u;
          SDL_GPUTextureRegion tdst;
          memset(&tdst, 0, sizeof tdst);
          tdst.texture = g->white_tex;
          tdst.w = 1u;
          tdst.h = 1u;
          tdst.d = 1u;
          SDL_UploadToGPUTexture(cp, &tsrc, &tdst, false);
          SDL_EndGPUCopyPass(cp);
        }
        SDL_SubmitGPUCommandBuffer(cmd);
      }
    }
    SDL_ReleaseGPUTransferBuffer(dev, wx);
  }

  b->name = "sdl3";
  b->kind = DP_GPU_MODE_SDL3;
  b->impl = g;
  b->render = sdl3_gpu_render;
  b->destroy = sdl3_gpu_destroy;
  return b;

fail:
  b->impl = g;
  sdl3_gpu_destroy(b);
  return NULL;
}

dp_gpu_backend *dp_gpu_sdl3_create_with_device(void *sdl_gpu_device, char *err, size_t err_size) {
  if (!sdl_gpu_device) {
    set_msg(err, err_size, "null SDL3 GPU device");
    return NULL;
  }
  if (!dp_gpu_sdl3_validate_shaders(err, err_size)) return NULL;
  return sdl3_gpu_create_internal((SDL_GPUDevice *)sdl_gpu_device, 0, err, err_size);
}

dp_gpu_backend *dp_gpu_sdl3_create(void *sdl_window_opt, char *err, size_t err_size) {
  (void)sdl_window_opt;
  if (!dp_gpu_sdl3_validate_shaders(err, err_size)) return NULL;

  SDL_GPUDevice *dev = SDL_CreateGPUDevice(
    SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL,
    false,
    NULL
  );
  if (!dev) {
    set_sdl3_err(err, err_size, "SDL_CreateGPUDevice unavailable");
    return NULL;
  }
  return sdl3_gpu_create_internal(dev, 1, err, err_size);
}
