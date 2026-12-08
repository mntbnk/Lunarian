// PSP GE display-list processor implementation.
#include "ge_processor.hpp"
#include "d3d11_ge_backend.hpp"

#include "psprecomp/common.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ff4_runner::gpu {
namespace {

float decode_float24(std::uint32_t data) noexcept {
    const std::uint32_t bits = (data & 0x00FFFFFFu) << 8u;
    float f{};
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

std::uint32_t resolve_ge_address(std::uint32_t addr) noexcept {
    return (addr & 0xFF000000u) == 0u ? (addr | 0x04000000u) : addr;
}

bool is_known_state_register(std::uint32_t cmd) noexcept {
    return cmd == 0x00u || cmd == 0xFFu ||
           (cmd >= 0x15u && cmd <= 0x28u) ||
           (cmd >= 0x2Cu && cmd <= 0x33u) ||
           (cmd >= 0x36u && cmd <= 0x38u) ||
           (cmd >= 0x42u && cmd <= 0x4Du) ||
           cmd == 0x50u || cmd == 0x51u ||
           (cmd >= 0x53u && cmd <= 0x58u) ||
           (cmd >= 0x5Bu && cmd <= 0xB5u) ||
           (cmd >= 0xB8u && cmd <= 0xC3u) ||
           (cmd >= 0xC5u && cmd <= 0xCAu) ||
           (cmd >= 0xCDu && cmd <= 0xD0u) ||
           (cmd >= 0xD2u && cmd <= 0xE9u) ||
           cmd == 0xEBu || cmd == 0xECu || cmd == 0xEEu;
}

void apply_state_register(psprecomp::GuestMemory &mem, GeContext &ge, std::uint32_t cmd,
                          std::uint32_t data) noexcept {
    ge.regs[cmd] = data;
    switch (cmd) {
    case 0x10u: // BASE
        ge.base_extended = (data & 0x000F0000u) << 8u;
        break;
    case 0x12u: // VTYPE
        ge.vertex_type = data;
        break;
    case 0x13u: // OFFSETADDR
        ge.offset_address = data << 8u;
        break;
    case 0x01u: // VADDR
        ge.vertex_address = ge.relative_address(data);
        break;
    case 0x02u: // IADDR
        ge.index_address = ge.relative_address(data);
        break;
    case 0x17u: ge.lighting_enabled = (data & 1u) != 0u; break;
    case 0x18u:
    case 0x19u:
    case 0x1Au:
    case 0x1Bu:
        ge.light_enabled[cmd - 0x18u] = (data & 1u) != 0u;
        break;
    case 0x1Du: ge.cull_enabled = (data & 1u) != 0u; break;
    case 0x1Eu: ge.texture.enabled = (data & 1u) != 0u; break;
    case 0x1Fu: ge.fog_enabled = (data & 1u) != 0u; break;
    case 0x20u: ge.dither_enabled = (data & 1u) != 0u; break;
    case 0x21u: ge.blend_enabled = (data & 1u) != 0u; break;
    case 0x22u: ge.alpha_test_enabled = (data & 1u) != 0u; break;
    case 0x23u: ge.depth_test_enabled = (data & 1u) != 0u; break;
    case 0x24u: ge.stencil_test_enabled = (data & 1u) != 0u; break;
    case 0x25u: ge.antialias_enabled = (data & 1u) != 0u; break;
    case 0x27u: ge.color_test_enabled = (data & 1u) != 0u; break;
    case 0x28u: ge.logic_op_enabled = (data & 1u) != 0u; break;
    case 0x50u: ge.shade_gouraud = (data & 1u) != 0u; break;
    case 0x51u: ge.reverse_normal = (data & 1u) != 0u; break;
    case 0x53u: ge.material_update = data & 7u; break;
    case 0x54u: ge.material_emissive = data & 0x00FFFFFFu; break;
    case 0x2Au: ge.bone_cursor = data & 0x7Fu; break;
    case 0x2Bu:
        if (ge.bone_cursor < ge.bones.size()) ge.bones[ge.bone_cursor] = decode_float24(data);
        ++ge.bone_cursor;
        break;
    case 0x3Au: ge.world_cursor = data & 0xFu; break;
    case 0x3Bu:
        if (ge.world_cursor < ge.world.size()) ge.world[ge.world_cursor] = decode_float24(data);
        ++ge.world_cursor;
        break;
    case 0x3Cu: ge.view_cursor = data & 0xFu; break;
    case 0x3Du:
        if (ge.view_cursor < ge.view.size()) ge.view[ge.view_cursor] = decode_float24(data);
        ++ge.view_cursor;
        break;
    case 0x3Eu: ge.proj_cursor = data & 0xFu; break;
    case 0x3Fu:
        if (ge.proj_cursor < ge.projection.size()) ge.projection[ge.proj_cursor] = decode_float24(data);
        ++ge.proj_cursor;
        break;
    case 0x40u: ge.tex_cursor = data & 0xFu; break;
    case 0x41u:
        if (ge.tex_cursor < ge.tex_matrix.size()) ge.tex_matrix[ge.tex_cursor] = decode_float24(data);
        ++ge.tex_cursor;
        break;
    case 0x42u: ge.vp_xscale = decode_float24(data); break;
    case 0x43u: ge.vp_yscale = decode_float24(data); break;
    case 0x44u: ge.vp_zscale = decode_float24(data); break;
    case 0x45u: ge.vp_xoffset = decode_float24(data); break;
    case 0x46u: ge.vp_yoffset = decode_float24(data); break;
    case 0x47u: ge.vp_zoffset = decode_float24(data); break;
    case 0x48u: ge.texture.scale_u = decode_float24(data); break;
    case 0x49u: ge.texture.scale_v = decode_float24(data); break;
    case 0x4Au: ge.texture.offset_u = decode_float24(data); break;
    case 0x4Bu: ge.texture.offset_v = decode_float24(data); break;
    case 0x4Cu: ge.offset_x = static_cast<float>(data & 0xFFFFu) / 16.0f; break;
    case 0x4Du: ge.offset_y = static_cast<float>(data & 0xFFFFu) / 16.0f; break;
    case 0x55u: ge.material_ambient = (ge.material_ambient & 0xFF000000u) | (data & 0x00FFFFFFu); break;
    case 0x56u: ge.material_diffuse = data & 0x00FFFFFFu; break;
    case 0x57u: ge.material_specular = data & 0x00FFFFFFu; break;
    case 0x58u: ge.material_ambient = (ge.material_ambient & 0x00FFFFFFu) | ((data & 0xFFu) << 24u); break;
    case 0x5Bu: ge.material_specular_coef = decode_float24(data); break;
    case 0x5Cu: ge.ambient_color = data & 0x00FFFFFFu; break;
    case 0x5Du: ge.ambient_alpha = data & 0xFFu; break;
    case 0x5Eu: ge.light_separate_specular = (data & 1u) != 0u; break;
    case 0x5Fu:
    case 0x60u:
    case 0x61u:
    case 0x62u:
        ge.light_type[cmd - 0x5Fu] = data;
        break;
    case 0x63u: case 0x64u: case 0x65u:
    case 0x66u: case 0x67u: case 0x68u:
    case 0x69u: case 0x6Au: case 0x6Bu:
    case 0x6Cu: case 0x6Du: case 0x6Eu: {
        const std::uint32_t idx = cmd - 0x63u;
        ge.light_pos[idx / 3u][idx % 3u] = decode_float24(data);
        break;
    }
    case 0x6Fu: case 0x70u: case 0x71u:
    case 0x72u: case 0x73u: case 0x74u:
    case 0x75u: case 0x76u: case 0x77u:
    case 0x78u: case 0x79u: case 0x7Au: {
        const std::uint32_t idx = cmd - 0x6Fu;
        ge.light_dir[idx / 3u][idx % 3u] = decode_float24(data);
        break;
    }
    case 0x7Bu: case 0x7Cu: case 0x7Du:
    case 0x7Eu: case 0x7Fu: case 0x80u:
    case 0x81u: case 0x82u: case 0x83u:
    case 0x84u: case 0x85u: case 0x86u: {
        const std::uint32_t idx = cmd - 0x7Bu;
        ge.light_att[idx / 3u][idx % 3u] = decode_float24(data);
        break;
    }
    case 0x87u: case 0x88u: case 0x89u: case 0x8Au:
        ge.light_spot_exp[cmd - 0x87u] = decode_float24(data);
        break;
    case 0x8Bu: case 0x8Cu: case 0x8Du: case 0x8Eu:
        ge.light_spot_cutoff[cmd - 0x8Bu] = decode_float24(data);
        break;
    case 0x8Fu: case 0x90u: case 0x91u:
    case 0x92u: case 0x93u: case 0x94u:
    case 0x95u: case 0x96u: case 0x97u:
    case 0x98u: case 0x99u: case 0x9Au: {
        const std::uint32_t idx = cmd - 0x8Fu;
        const std::uint32_t light = idx / 3u;
        const std::uint32_t comp = idx % 3u;
        if (comp == 0u) ge.light_ambient[light] = data & 0x00FFFFFFu;
        else if (comp == 1u) ge.light_diffuse[light] = data & 0x00FFFFFFu;
        else ge.light_specular[light] = data & 0x00FFFFFFu;
        break;
    }
    case 0x9Bu: ge.cull_cw = (data & 1u) != 0u; break;
    case 0x9Cu:
        ge.fb_address = resolve_ge_address((ge.fb_address & 0xFF000000u) | (data & 0x00FFFFFFu));
        break;
    case 0x9Du:
        ge.fb_stride = data & 0xFFFFu;
        ge.fb_address = resolve_ge_address((ge.fb_address & 0x00FFFFFFu) | ((data << 8u) & 0xFF000000u));
        break;
    case 0x9Eu:
        ge.zb_address = resolve_ge_address((ge.zb_address & 0xFF000000u) | (data & 0x00FFFFFFu));
        break;
    case 0x9Fu:
        ge.zb_stride = data & 0xFFFFu;
        ge.zb_address = resolve_ge_address((ge.zb_address & 0x00FFFFFFu) | ((data << 8u) & 0xFF000000u));
        break;
    case 0xA0u:
        ge.texture.address = resolve_ge_address((ge.texture.address & 0xFF000000u) | (data & 0x00FFFFFFu));
        break;
    case 0xA8u:
        ge.texture.buffer_width = data & 0xFFFFu;
        ge.texture.address = resolve_ge_address((ge.texture.address & 0x00FFFFFFu) | ((data << 8u) & 0xFF000000u));
        break;
    case 0xB0u:
        ge.texture.clut_address = resolve_ge_address((ge.texture.clut_address & 0xFF000000u) | (data & 0x00FFFFFFu));
        break;
    case 0xB1u:
        ge.texture.clut_address =
            resolve_ge_address((ge.texture.clut_address & 0x00FFFFFFu) | ((data << 8u) & 0xFF000000u));
        break;
    case 0xB8u:
        ge.texture.width = static_cast<std::uint16_t>(1u << (data & 0xFu));
        ge.texture.height = static_cast<std::uint16_t>(1u << ((data >> 8u) & 0xFu));
        break;
    case 0xC0u:
        ge.tex_map_mode = data & 3u;
        ge.tex_proj_mode = (data >> 8u) & 3u;
        break;
    case 0xC2u: ge.texture.swizzled = (data & 1u) != 0u; break;
    case 0xC3u: ge.texture.format = static_cast<TextureFormat>(data & 0xFu); break;
    case 0xC4u: { // CLOAD
        const std::uint32_t blocks = (data & 0x7Fu) == 0x40u ? 0x40u : (data & 0x3Fu);
        const std::uint32_t bytes = std::min<std::uint32_t>(blocks * 32u, static_cast<std::uint32_t>(ge.clut_ram.size()));
        if (bytes != 0u && ge.texture.clut_address != 0u && mem.contains(ge.texture.clut_address, bytes)) {
            const std::uint8_t *raw = mem.raw_pointer(ge.texture.clut_address, bytes);
            if (raw != nullptr) {
                std::memcpy(ge.clut_ram.data(), raw, bytes);
            } else {
                mem.copy_out(ge.texture.clut_address, std::span<std::uint8_t>(ge.clut_ram.data(), bytes));
            }
            ge.clut_ram_bytes = bytes;
            ge.clut_ram_hash = fast_hash_bytes(ge.clut_ram.data(), bytes) ^ (static_cast<std::uint64_t>(bytes) << 32u);
            ++ge.stats.clut_loads;
        }
        break;
    }
    case 0xC5u: // CLUTFMT
        ge.texture.clut_format = data & 3u;
        ge.texture.clut_shift = (data >> 2u) & 0x1Fu;
        ge.texture.clut_mask = (data >> 8u) & 0xFFu;
        ge.texture.clut_offset = (data >> 16u) & 0x1Fu;
        break;
    case 0xC6u:
        ge.texture.min_filter = data & 7u;
        ge.texture.mag_filter = (data >> 8u) & 1u;
        break;
    case 0xC7u:
        ge.texture.wrap_s = data & 1u;
        ge.texture.wrap_t = (data >> 8u) & 1u;
        break;
    case 0xC9u:
        ge.texture.function = data & 7u;
        ge.texture.alpha_from_texture = ((data >> 8u) & 1u) != 0u;
        ge.texture.color_double = ((data >> 16u) & 1u) != 0u;
        break;
    case 0xCAu: ge.texture.tex_env_color = data & 0x00FFFFFFu; break;
    case 0xCBu: // TEXFLUSH
        ge.on_texflush();
        ++ge.stats.tex_flushes;
        break;
    case 0xCDu: ge.fog_end = decode_float24(data); break;
    case 0xCEu: ge.fog_scale = decode_float24(data); break;
    case 0xCFu: ge.fog_color = data & 0x00FFFFFFu; break;
    case 0xD2u: ge.fb_format = data & 3u; break;
    case 0xD3u:
        ge.clear_mode = (data & 1u) != 0u;
        ge.clear_color = (data & 0x100u) != 0u;
        ge.clear_alpha = (data & 0x200u) != 0u;
        ge.clear_depth = (data & 0x400u) != 0u;
        break;
    case 0xD4u:
        ge.scissor_x1 = static_cast<std::int32_t>(data & 0x3FFu);
        ge.scissor_y1 = static_cast<std::int32_t>((data >> 10u) & 0x3FFu);
        break;
    case 0xD5u:
        ge.scissor_x2 = static_cast<std::int32_t>(data & 0x3FFu);
        ge.scissor_y2 = static_cast<std::int32_t>((data >> 10u) & 0x3FFu);
        break;
    case 0xD6u: ge.min_z = static_cast<std::uint16_t>(data & 0xFFFFu); break;
    case 0xD7u: ge.max_z = static_cast<std::uint16_t>(data & 0xFFFFu); break;
    case 0xD8u: ge.color_test_func = data & 3u; break;
    case 0xD9u: ge.color_test_ref = data & 0x00FFFFFFu; break;
    case 0xDAu: ge.color_test_mask = data & 0x00FFFFFFu; break;
    case 0xDBu:
        ge.alpha_func = data & 7u;
        ge.alpha_ref = (data >> 8u) & 0xFFu;
        ge.alpha_mask = (data >> 16u) & 0xFFu;
        break;
    case 0xDCu:
        ge.stencil_func = data & 7u;
        ge.stencil_ref = (data >> 8u) & 0xFFu;
        ge.stencil_mask = (data >> 16u) & 0xFFu;
        break;
    case 0xDDu:
        ge.stencil_sfail = data & 7u;
        ge.stencil_zfail = (data >> 8u) & 7u;
        ge.stencil_zpass = (data >> 16u) & 7u;
        break;
    case 0xDEu: ge.depth_func = data & 7u; break;
    case 0xDFu:
        ge.blend_src = data & 0xFu;
        ge.blend_dst = (data >> 4u) & 0xFu;
        ge.blend_op = (data >> 8u) & 7u;
        break;
    case 0xE0u: ge.blend_fixa = data & 0x00FFFFFFu; break;
    case 0xE1u: ge.blend_fixb = data & 0x00FFFFFFu; break;
    case 0xE2u:
    case 0xE3u:
    case 0xE4u:
    case 0xE5u: {
        const std::uint32_t row = cmd - 0xE2u;
        for (std::uint32_t i = 0u; i < 4u; ++i) {
            const std::int32_t v = static_cast<std::int32_t>((data >> (i * 4u)) & 0xFu);
            ge.dither_matrix[row][i] = static_cast<std::int8_t>(v >= 8 ? (v - 16) : v);
        }
        break;
    }
    case 0xE6u: ge.logic_op = data & 0xFu; break;
    case 0xE7u: ge.depth_write_enabled = (data & 1u) == 0u; break;
    case 0xE8u: ge.color_write_mask = (ge.color_write_mask & 0xFF000000u) | (data & 0x00FFFFFFu); break;
    case 0xE9u: ge.color_write_mask = (ge.color_write_mask & 0x00FFFFFFu) | ((data & 0xFFu) << 24u); break;
    default:
        break;
    }
}

} // namespace

bool execute_ge_list(psprecomp::GuestMemory &memory, GeContext &ge, GeListExecution &state,
                     std::uint32_t stall, const GeCallbackSink &on_callback) {
    std::uint32_t pc = state.next_pc & 0x0FFFFFFFu;
    const std::uint32_t canonical_stall = stall & 0x0FFFFFFFu;
    state.error.clear();
    ge.begin_list_validation();

    for (std::uint32_t step = 0u; step < 2'000'000u; ++step) {
        if (canonical_stall != 0u && pc == canonical_stall) {
            state.next_pc = pc;
            return true;
        }
        if ((pc & 3u) != 0u || !memory.contains(pc, 4u)) {
            state.next_pc = pc;
            state.error = "GE list PC out of bounds: " + psprecomp::hex32(pc);
            return false;
        }
        const std::uint32_t cmd_pc = pc;
        const std::uint32_t word = memory.load32(pc);
        const std::uint32_t cmd = word >> 24u;
        const std::uint32_t data = word & 0x00FFFFFFu;
        pc += 4u;
        if (ge.trace_commands && (cmd == 0x04u || cmd == 0x05u || cmd == 0x06u || cmd == 0xEAu)) {
            std::FILE *trace_out = ge.trace_stream != nullptr ? ge.trace_stream : stderr;
            std::fprintf(trace_out,
                         "[ge] pc=%08X cmd=%02X data=%06X fb=%08X/%u/%u vtype=%06X va=%08X ia=%08X "
                         "mat=%08X clr=%d/%X cull=%d/%d z=%d/%u/w%d a=%d/%u/%02X/%02X lt=%d aa=%d fog=%d "
                         "tmap=%X clut=%06X dith=%d msk=%08X "
                         "tex=%d(%08X,%u,%ux%u/%u,swz=%d,fn=%u,tcc=%d,flt=%u/%u) "
                         "blend=%d(%u,%u,%u,fa=%06X,fb=%06X) st=%d(%u,%02X,%02X,op=%u/%u/%u)\n",
                         cmd_pc, cmd, data, ge.fb_address, ge.fb_stride, ge.fb_format, ge.vertex_type,
                         ge.vertex_address, ge.index_address, ge.material_ambient,
                         ge.clear_mode ? 1 : 0,
                         (ge.clear_color ? 1u : 0u) | (ge.clear_alpha ? 2u : 0u) | (ge.clear_depth ? 4u : 0u),
                         ge.cull_enabled ? 1 : 0, ge.cull_cw ? 1 : 0,
                         ge.depth_test_enabled ? 1 : 0, ge.depth_func, ge.depth_write_enabled ? 1 : 0,
                         ge.alpha_test_enabled ? 1 : 0, ge.alpha_func, ge.alpha_ref, ge.alpha_mask,
                         ge.lighting_enabled ? 1 : 0, ge.antialias_enabled ? 1 : 0, ge.fog_enabled ? 1 : 0,
                         ge.regs[0xC0u] & 0xFFFFu, ge.regs[0xC5u],
                         ge.dither_enabled ? 1 : 0, ge.color_write_mask,
                         ge.texture.enabled ? 1 : 0, ge.texture.address, static_cast<unsigned>(ge.texture.format),
                         ge.texture.width, ge.texture.height, ge.texture.buffer_width, ge.texture.swizzled ? 1 : 0,
                         ge.texture.function, ge.texture.alpha_from_texture ? 1 : 0,
                         ge.texture.min_filter, ge.texture.mag_filter,
                         ge.blend_enabled ? 1 : 0, ge.blend_op, ge.blend_src, ge.blend_dst,
                         ge.blend_fixa, ge.blend_fixb,
                         ge.stencil_test_enabled ? 1 : 0, ge.stencil_func, ge.stencil_ref, ge.stencil_mask,
                         ge.stencil_sfail, ge.stencil_zfail, ge.stencil_zpass);
        }

        switch (cmd) {
        case 0x00u: // NOP
        case 0xCCu: // TEXSYNC
        case 0xFFu:
            continue;
        case 0x01u: // VADDR
        case 0x02u: // IADDR
        case 0x10u: // BASE
        case 0x12u: // VTYPE
        case 0x13u: // OFFSETADDR
        case 0x2Au:
        case 0x2Bu:
        case 0x3Au:
        case 0x3Bu:
        case 0x3Cu:
        case 0x3Du:
        case 0x3Eu:
        case 0x3Fu:
        case 0x40u:
        case 0x41u:
        case 0xC4u: // CLOAD
        case 0xCBu: // TEXFLUSH
            apply_state_register(memory, ge, cmd, data);
            continue;
        case 0x14u: // ORIGIN: sets OFFSETADDR to the address of this command
            ge.offset_address = cmd_pc;
            ge.regs[cmd] = data;
            continue;
        case 0x04u: // PRIM
            rasterize_primitive(memory, ge, data);
            continue;
        case 0x05u: // BEZIER
            rasterize_bezier(memory, ge, data);
            continue;
        case 0x06u: // SPLINE
            rasterize_spline(memory, ge, data);
            continue;
        case 0x07u: // BBOX
            evaluate_bounding_box(memory, ge, data & 0xFFFFu);
            continue;
        case 0x08u: // JUMP
            pc = ge.relative_address(data) & 0x0FFFFFFCu;
            continue;
        case 0x09u: // BJUMP
            if (!ge.bbox_visible) pc = ge.relative_address(data) & 0x0FFFFFFCu;
            continue;
        case 0x0Au: // CALL: pushes return PC AND OFFSETADDR (BASE is NOT stacked)
            if (state.call_stack.size() >= 32u) {
                state.next_pc = cmd_pc;
                state.error = "GE CALL stack overflow at " + psprecomp::hex32(cmd_pc);
                return false;
            }
            state.call_stack.push_back(CallFrame{pc, ge.offset_address});
            pc = ge.relative_address(data) & 0x0FFFFFFCu;
            continue;
        case 0x0Bu: // RET: restores PC AND OFFSETADDR
            if (!state.call_stack.empty()) {
                const CallFrame frame = state.call_stack.back();
                state.call_stack.pop_back();
                pc = frame.return_pc;
                ge.offset_address = frame.saved_offset;
            }
            continue;
        case 0x0Eu: // SIGNAL
            if (on_callback) on_callback(false, data & 0xFFFFu);
            continue;
        case 0x0Fu: // FINISH
            state.saw_finish = true;
            state.finish_token = data & 0xFFFFu;
            continue;
        case 0x0Cu: // END
            if (ge.hw_backend != nullptr && ge.hw_backend->ready()) {
                ge.hw_backend->flush(&memory);
            }
            state.next_pc = pc;
            state.finished = true;
            ++ge.stats.lists_processed;
            memory.memory_barrier();
            if (state.saw_finish && on_callback) on_callback(true, state.finish_token);
            return true;
        case 0xEAu: // TRXKICK
            execute_block_transfer(memory, ge, data);
            continue;
        default:
            if (is_known_state_register(cmd)) {
                apply_state_register(memory, ge, cmd, data);
                continue;
            }
            state.next_pc = cmd_pc;
            state.error = "Unsupported GE command " + psprecomp::hex32(word) + " at " + psprecomp::hex32(cmd_pc);
            return false;
        }
    }
    state.next_pc = pc;
    state.error = "GE display list exceeded 2M command budget at " + psprecomp::hex32(pc);
    return false;
}

} // namespace ff4_runner::gpu
