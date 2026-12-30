#include "ui/house_options.hpp"

#include "omsi/route_map_gen.hpp"
#include "ui/i18n.hpp"

#include <imgui.h>

namespace omsi::ui {
namespace {

void hint(const char* text) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) return;
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

} // namespace

bool draw_house_options(routegen::Options& opt) {
    using i18n::tr_lit;
    bool changed = false;
    ImGui::BeginDisabled(!opt.buildings);
    changed |= ImGui::Checkbox(tr_lit("Edificios 3D propios (sin Google)"), &opt.own_buildings);
    changed |= ImGui::Checkbox(tr_lit("Línea de trolebús/tranvía: cables en todo el recorrido"), &opt.trolley_tram);
    hint(tr_lit("Los edificios 3D los arma Feditor: los contornos de OpenStreetMap y casas hechas acá donde faltan. No se bajan los contornos ni las alturas de Google/Overture. Donde OpenStreetMap tiene poco dibujado, la ciudad sale más inventada."));
    changed |= ImGui::Checkbox(tr_lit("Casas optimizadas"), &opt.slim_houses);
    hint(tr_lit("Sólo hace las paredes que se ven desde las calles del mapa: menos vértices y más fps. Si después editás el mapa y "
                "agregás calles atrás, esas casas no tienen pared de ese lado."));
    ImGui::BeginDisabled(!opt.slim_houses);
    ImGui::Indent();
    changed |= ImGui::Checkbox(tr_lit("Dejar los techos"), &opt.keep_roofs);
    ImGui::Unindent();
    hint(tr_lit("Con techo las sombras salen enteras y las casas se ven bien desde arriba. Sin techo pesan todavía menos, pero desde "
                "un puente o en el editor se ven huecas."));
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    return changed;
}

} // namespace omsi::ui
