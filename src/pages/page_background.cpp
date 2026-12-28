// Settings > General > Background: the picture behind the launcher. The launcher's own, one of the player's (any image
// Windows reads, kept as a JPEG in the user data folder's launcher\, so that the file may go) or one of the game's own
// files (game::kBackdropArt, read by the module from the player's copy, kept there too: the launcher does not read the
// game's files to open). The row opens a gallery over the section's rows, drawn like the note highway's.

#include <algorithm>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui_internal.h>

#include "app.h"
#include "dlc.h"
#include "game.h"
#include "launcher_log.h"
#include "pages.h"
#include "ui/backdrop.h"
#include "ui/board.h"
#include "ui/gfx.h"

namespace launcher {

using namespace ui;

namespace {

constexpr const char* kOwn = "own";
constexpr std::span<const game::BackdropArt> kArt = game::kBackdropArt;
// The player's picture is kept no larger than this: a 4K screen's, wider for an ultrawide one.
constexpr int kOwnWidth = 5120, kOwnHeight = 2880;
// The gallery's pictures' width in pixels.
constexpr int kThumbWidth = 512;
// The parts that stay in view: the launcher's own picture's as backdrop.cpp cuts it, the player's its middle, a little up.
constexpr ImVec2 kOriginalFocus(1.0f, 0.4f);
constexpr ImVec2 kOwnFocus(0.5f, 0.4f);
constexpr ImU32 kText = Hex(0xD8CEC8);

std::filesystem::path Folder(const std::filesystem::path& exe_dir) { return GameUserDataFolder(exe_dir) / L"launcher"; }
std::filesystem::path OwnFile(const std::filesystem::path& exe_dir) { return Folder(exe_dir) / L"background_own.jpg"; }
std::filesystem::path ArtFile(const std::filesystem::path& exe_dir) { return Folder(exe_dir) / L"background_game.jpg"; }

// The game's picture with that id; -1: none.
int ArtOf(std::string_view id) {
  for (size_t i = 0; i < kArt.size(); ++i) {
    if (id == kArt[i].id) return int(i);
  }
  return -1;
}

uint32_t BackgroundRgb() {
  const ImU32 c = col::kBackground;
  return (c >> IM_COL32_R_SHIFT & 0xFF) << 16 | (c >> IM_COL32_G_SHIFT & 0xFF) << 8 | (c >> IM_COL32_B_SHIFT & 0xFF);
}

// A picture of the game as it is seen: over the launcher's color where it is transparent, in the shape the game draws it.
std::optional<Rgba> Shown(const game::BackdropArt& art, Rgba picture, int width) {
  Flatten(picture, BackgroundRgb());
  const float aspect = art.aspect > 0.0f ? art.aspect : float(picture.width) / float(picture.height);
  return StretchPicture(picture, width, std::max(1, int(float(width) / aspect + 0.5f)));
}

// The picture over `rect`, cut to its shape around `focus` as the background is cut to the window's.
void DrawCover(ImTextureID texture, float aspect, ImVec2 focus, const ImRect& rect, float rounding) {
  const float shape = rect.GetWidth() / rect.GetHeight();
  ImVec2 size(1.0f, 1.0f);
  (shape > aspect ? size.y : size.x) = shape > aspect ? aspect / shape : shape / aspect;
  const ImVec2 from((1.0f - size.x) * focus.x, (1.0f - size.y) * focus.y);
  ImGui::GetWindowDrawList()->AddImageRounded(texture, Snap(rect.Min), Snap(rect.Max), from,
                                              ImVec2(from.x + size.x, from.y + size.y), IM_COL32_WHITE, Radius(rounding));
}

float ChipOn(float x, float cy, const std::string& text, ImU32 fill, ImU32 ink) {
  constexpr Type kChip{Font::kMonoBold, 11, 0.12f};
  const std::string label = Upper(text);
  const float w = MeasureText(kChip, label).x + Px(14.0f);
  FillRect(ImRect(ImVec2(x, cy - Px(10.0f)), ImVec2(x + w, cy + Px(10.0f))), fill, 6.0f);
  LabelMid(kChip, x + Px(7.0f), cy, ink, label);
  return w;
}

}  // namespace

void UseBackground(const std::string& background, const std::filesystem::path& exe_dir) {
  if (background == kOwn) {
    SetBackdrop(OwnFile(exe_dir), kOwnFocus.x, kOwnFocus.y);
  } else if (const int art = ArtOf(background); art >= 0) {
    SetBackdrop(ArtFile(exe_dir), kArt[size_t(art)].focus_x, kArt[size_t(art)].focus_y);
  } else {
    SetBackdrop({});
  }
}

std::string App::BackgroundName(const std::string& background) const {
  if (background == kOwn) return t_.background_own;
  const int at = ArtOf(background);
  if (at < 0) return t_.background_original;
  const game::BackdropArt& art = kArt[size_t(at)];
  if (!art.other) return art.name;
  char text[160];
  std::snprintf(text, sizeof(text), t_.background_warrior, art.name);
  return text;
}

void App::OpenBackgrounds() {
  if (backgrounds_.open) return;
  backgrounds_ = BackgroundGallery{};
  backgrounds_.open = true;
  // The gallery's pictures, small, as they are read: the launcher's, the player's, then the game's.
  auto job = std::make_shared<BackgroundPictures>();
  const auto add = [job](std::string value, std::optional<Rgba> picture) {
    if (!picture) return;
    std::lock_guard lock(job->mutex);
    job->ready.push_back({std::move(value), std::move(*picture)});
  };
  job->done = std::async(std::launch::async, [job, add, module = module_.get(), exe_dir = exe_dir_] {
    add("", DecodeUprightPicture(GameBackdropFile(), kThumbWidth, kThumbWidth, BackgroundRgb()));
    if (job->cancel) return;
    add(kOwn, LoadUprightPicture(OwnFile(exe_dir), kThumbWidth, kThumbWidth, BackgroundRgb()));
    std::vector<size_t> all(kArt.size());
    for (size_t i = 0; i < all.size(); ++i) all[i] = i;
    if (job->cancel || all.empty()) return;
    module->ReadBackdropArt(all, [&](size_t i, Rgba&& picture) {
      const game::BackdropArt& art = kArt[i];
      add(art.id, Shown(art, std::move(picture), kThumbWidth));
      return !job->cancel;
    });
  });
  background_pictures_ = std::move(job);
}

void App::CloseBackgrounds() {
  backgrounds_ = BackgroundGallery{};
  if (background_pictures_) background_pictures_->cancel = true;
}

void App::ReleaseBackgroundThumbs() {
  for (auto& [value, thumb] : background_thumbs_) gfx::DestroyTexture(thumb.texture);
  background_thumbs_.clear();
}

void App::BrowseBackground() {
  static constexpr SDL_DialogFileFilter kFilters[] = {{"JPG, PNG", "jpg;jpeg;png;bmp;webp;heic"}};
  auto* holder = new std::shared_ptr<DialogResult>(background_dialog_);
  SDL_ShowOpenFileDialog(
      [](void* userdata, const char* const* files, int) {
        auto* result = static_cast<std::shared_ptr<DialogResult>*>(userdata);
        if (files && files[0]) {
          std::lock_guard lock((*result)->mutex);
          (*result)->path = files[0];
        }
        delete result;
      },
      holder, window_, kFilters, 1, nullptr, false);
}

void App::ChooseBackground(const std::string& value) {
  if (background_saving_.valid()) return;  // one at a time
  backgrounds_.notice.clear();
  const auto use = [this](const std::string& background) {
    settings_.o.background = background;
    UseBackground(background, exe_dir_);
    Log("background: %s", background.empty() ? "the launcher's own" : background.c_str());
    Changed();
    backgrounds_.close = true;
  };
  if (value.empty()) {
    use(value);
    return;
  }
  if (value == kOwn) {
    std::error_code ec;
    if (std::filesystem::exists(OwnFile(exe_dir_), ec)) {
      use(value);
    } else {
      BrowseBackground();
    }
    return;
  }
  const int art = ArtOf(value);
  if (art < 0) return;
  background_saving_ = std::async(std::launch::async, [value, art, module = module_.get(), exe_dir = exe_dir_] {
    BackgroundSaved saved{value, BackgroundSaved::kUnreadable};
    module->ReadBackdropArt({size_t(art)}, [&](size_t i, Rgba&& picture) {
      const int width = picture.width;
      const std::optional<Rgba> shown = Shown(kArt[i], std::move(picture), width);
      std::error_code ec;
      std::filesystem::create_directories(Folder(exe_dir), ec);
      saved.result = shown && SaveJpeg(ArtFile(exe_dir), *shown) ? BackgroundSaved::kSaved : BackgroundSaved::kUnwritable;
      return false;
    });
    return saved;
  });
}

void App::PollBackgrounds() {
  // The file dialog's answer: the picture kept as the launcher's copy.
  std::optional<std::string> chosen;
  {
    std::lock_guard lock(background_dialog_->mutex);
    chosen.swap(background_dialog_->path);
  }
  if (chosen && !background_saving_.valid()) {
    backgrounds_.notice.clear();
    const std::filesystem::path path(std::u8string(chosen->begin(), chosen->end()));
    background_saving_ = std::async(std::launch::async, [path, exe_dir = exe_dir_] {
      const std::optional<Rgba> picture = LoadUprightPicture(path, kOwnWidth, kOwnHeight, BackgroundRgb());
      if (!picture) return BackgroundSaved{kOwn, BackgroundSaved::kUnreadable};
      std::error_code ec;
      std::filesystem::create_directories(Folder(exe_dir), ec);
      return BackgroundSaved{kOwn, SaveJpeg(OwnFile(exe_dir), *picture) ? BackgroundSaved::kSaved
                                                                       : BackgroundSaved::kUnwritable};
    });
  }
  if (background_saving_.valid() && background_saving_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    const BackgroundSaved saved = background_saving_.get();
    if (saved.result == BackgroundSaved::kSaved) {
      settings_.o.background = saved.value;
      UseBackground(saved.value, exe_dir_);
      Changed();
      backgrounds_.close = true;
    } else {
      backgrounds_.notice = saved.result == BackgroundSaved::kUnreadable ? t_.background_unreadable : t_.background_unwritable;
    }
    Log("background: %s %s", saved.value.c_str(),
        saved.result == BackgroundSaved::kSaved         ? "saved"
        : saved.result == BackgroundSaved::kUnreadable ? "could not be read"
                                                        : "could not be written");
  }
  // Before anything is drawn: the last frame's tiles used them.
  if (!backgrounds_.open && !background_thumbs_.empty()) ReleaseBackgroundThumbs();
  if (!background_pictures_) return;
  std::vector<std::pair<std::string, Rgba>> ready;
  {
    std::lock_guard lock(background_pictures_->mutex);
    ready.swap(background_pictures_->ready);
  }
  if (backgrounds_.open) {
    for (auto& [value, picture] : ready) {
      BackgroundThumb thumb{gfx::CreateTexture(picture.pixels.data(), picture.width, picture.height),
                            float(picture.width) / float(picture.height)};
      if (thumb.texture == ImTextureID_Invalid) continue;
      BackgroundThumb& kept = background_thumbs_[value];
      gfx::DestroyTexture(kept.texture);
      kept = thumb;
    }
  }
  if (background_pictures_->done.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    std::lock_guard lock(background_pictures_->mutex);
    if (background_pictures_->ready.empty()) background_pictures_->finished = true;
  }
  if (background_pictures_->finished) background_pictures_.reset();
}

void App::BackgroundsBoard(const ImRect& area) {
  constexpr const char* kPopup = "##backgrounds_board";
  BackgroundGallery& state = backgrounds_;
  if (!state.opened) ImGui::OpenPopup(kPopup);
  ImGui::SetNextWindowPos(area.Min);
  ImGui::SetNextWindowSize(area.GetSize());
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
  if (!ImGui::BeginPopup(kPopup, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground)) {
    ImGui::PopStyleVar(4);
    if (state.opened) CloseBackgrounds();  // closed by a click outside it
    return;
  }
  const bool first = !state.opened;
  state.opened = true;
  const ImGuiContext& g = *GImGui;

  // The entries, in their groups: the launcher's and the player's, the game's characters, its places.
  struct Group {
    const char* title;
    std::vector<std::string> values;
  };
  std::vector<Group> groups = {{nullptr, {"", kOwn}}, {t_.background_characters, {}}, {t_.background_venues, {}}};
  for (const game::BackdropArt& art : kArt) groups[art.venue ? 2 : 1].values.push_back(art.id);

  // An id the game does not have (an older file's) is the original.
  const std::string current = settings_.o.background == kOwn || ArtOf(settings_.o.background) >= 0 ? settings_.o.background : "";

  const ImRect panel(ImVec2(area.Max.x - Px(508.0f), area.Min.y), area.Max);
  const float grid_right = panel.Min.x - Px(30.0f);
  constexpr Type kKicker{Font::kMonoBold, 13, 0.16f};
  constexpr Type kTitle{Font::kTitle, 44, -0.02f};
  DrawLabel(kKicker, ImVec2(area.Min.x, area.Min.y + Px(6.0f)), col::kAccent,
            Upper(std::string(t_.nav_general) + " \xE2\x80\xBA " + t_.background));
  DrawLabel(kTitle, ImVec2(area.Min.x, area.Min.y + Px(30.0f)), col::kText, t_.background_choose, Px(44.0f * 1.1f));

  // The tiles: each its picture, its name, "IN USE" on the one in use.
  const float foot_h = Px(40.0f);
  const ImRect grid(ImVec2(area.Min.x, area.Min.y + Px(98.0f)), ImVec2(grid_right + Px(12.0f), area.Max.y - foot_h));
  BeginScroll("##backgrounds", grid);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float gap = Px(14.0f);
  const float avail = grid_right - grid.Min.x - Px(2.0f);
  const int columns = std::max(2, int((avail + gap) / (Px(200.0f) + gap)));
  const float tile_w = std::floor((avail - gap * float(columns - 1)) / float(columns));
  const float pic_h = std::floor((tile_w - Px(16.0f)) * 9.0f / 16.0f);
  const float tile_h = pic_h + Px(52.0f);
  constexpr Type kGroup{Font::kMonoBold, 13, 0.16f};
  constexpr Type kName{Font::kUiSemiBold, 16};
  std::string focus, hovered;
  bool any_focus = false, any_hovered = false;
  float y = origin.y + Px(4.0f);
  for (const Group& group : groups) {
    if (group.values.empty()) continue;
    if (group.title) {
      y += Px(10.0f);
      DrawLabel(kGroup, ImVec2(origin.x + Px(2.0f), y), ink::kWarmNote, Upper(group.title));
      y += LineHeight(kGroup) + Px(12.0f);
    }
    for (size_t i = 0; i < group.values.size(); ++i) {
      const std::string& value = group.values[i];
      const int column = int(i) % columns;
      const float x = origin.x + Px(1.0f) + float(column) * (tile_w + gap);
      const float top = y + float(int(i) / columns) * (tile_h + gap);
      const ImRect r(ImVec2(x, top), ImVec2(x + tile_w, top + tile_h));
      const bool in_use = value == current;
      ImGui::PushID(value.empty() ? "original" : value.c_str());
      if (first && in_use) ImGui::SetKeyboardFocusHere();
      const ItemState tile = Item("##tile", r);
      if (first && in_use) RequestFocus(ImGui::GetItemID(), gamepad_used_ || SDL_HasGamepad());
      ImGui::PopID();
      FillRect(r, Hex(0xFFFFFF, tile.focused || tile.hovered ? 14 : 8), 14.0f);
      if (in_use) {
        StrokeRect(r, col::kAccent, 14.0f, 2.0f);
      } else if (tile.focused) {
        StrokeRect(r, Hex(0xFFFFFF, 220), 14.0f, 2.0f);
      }
      if (tile.focused && in_use) {
        StrokeRect(ImRect(ImVec2(r.Min.x - Px(4.0f), r.Min.y - Px(4.0f)), ImVec2(r.Max.x + Px(4.0f), r.Max.y + Px(4.0f))),
                   Hex(0xFFFFFF, 200), 17.0f, 2.0f);
      }
      const ImRect pic(ImVec2(r.Min.x + Px(8.0f), r.Min.y + Px(8.0f)),
                       ImVec2(r.Max.x - Px(8.0f), r.Min.y + Px(8.0f) + pic_h));
      const auto thumb = background_thumbs_.find(value);
      if (thumb != background_thumbs_.end()) {
        DrawCover(thumb->second.texture, thumb->second.aspect, BackgroundFocus(value), pic, 10.0f);
      } else {
        FillRect(pic, Hex(0xFFFFFF, 14), 10.0f);
        if (value == kOwn) {
          DrawIcon(Icon::kPlus, ImVec2(pic.GetCenter().x - Px(16.0f), pic.GetCenter().y - Px(16.0f)), 32.0f,
                   col::kAccent, 2.0f);
        }
      }
      if (in_use) ChipOn(pic.Min.x + Px(8.0f), pic.Max.y - Px(16.0f), t_.background_in_use, col::kAccent, col::kOnAccent);
      LabelMid(kName, r.Min.x + Px(10.0f), pic.Max.y + Px(22.0f), col::kText,
               Ellipsize(kName, BackgroundName(value), r.GetWidth() - Px(16.0f)));
      if (tile.focused) focus = value, any_focus = true;
      if (tile.hovered) hovered = value, any_hovered = true;
      if (tile.pressed) ChooseBackground(value);
    }
    y += float((int(group.values.size()) + columns - 1) / columns) * (tile_h + gap);
  }
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(grid_right - grid.Min.x, y - origin.y + Px(10.0f)));
  FadeScrollEnd(grid, grid);
  EndScroll();
  if (any_focus) state.focus = focus, state.focus_valid = true;
  const std::string shown = any_hovered && !g.NavCursorVisible ? hovered
                            : state.focus_valid                ? state.focus
                                                               : current;

  // The foot: what went wrong, or that a picture of the player's is kept.
  constexpr Type kFoot{Font::kUiRegular, 16};
  LabelMid(kFoot, area.Min.x + Px(6.0f), area.Max.y - foot_h * 0.5f, state.notice.empty() ? ink::kWarmNote : ink::kRed,
           Ellipsize(kFoot, state.notice.empty() ? std::string(t_.background_foot) : state.notice, grid_right - area.Min.x));

  // The panel: the picture as the launcher shows it, its name, where it comes from, the keys.
  ui::DrawPanel(panel, 24.0f);
  const ImRect inner(ImVec2(panel.Min.x + Px(28.0f), panel.Min.y + Px(28.0f)),
                     ImVec2(panel.Max.x - Px(28.0f), panel.Max.y - Px(26.0f)));
  const ImRect view(inner.Min, ImVec2(inner.Max.x, inner.Min.y + std::floor(inner.GetWidth() * 9.0f / 16.0f)));
  FillRect(view, Hex(0x140E0C), 12.0f);
  if (const auto thumb = background_thumbs_.find(shown); thumb != background_thumbs_.end()) {
    DrawCover(thumb->second.texture, thumb->second.aspect, BackgroundFocus(shown), view, 12.0f);
  }
  float py = view.Max.y + Px(24.0f);
  constexpr Type kBig{Font::kTitle, 34, -0.01f};
  constexpr Type kNote{Font::kUiRegular, 18};
  py += DrawParagraph(kBig, ImVec2(inner.Min.x, py), inner.GetWidth(), 1.15f, col::kText, BackgroundName(shown)) + Px(12.0f);
  DrawParagraph(kNote, ImVec2(inner.Min.x, py), inner.GetWidth(), 1.45f, kText,
                shown == kOwn ? t_.background_own_text : shown.empty() ? t_.background_original_text : t_.background_art_text);
  {
    const float line = inner.Max.y - Px(110.0f);
    FillRect(ImRect(ImVec2(inner.Min.x, line), ImVec2(inner.Max.x, line + Snap(Px(1.0f)))), Hex(0xFFFFFF, 20));
    constexpr Type kKey{Font::kUiSemiBold, 18};
    struct KeyLine {
      PadButton key;
      const char* label;
    };
    const KeyLine keys[] = {{PadButton::kA, t_.hint_choose}, {PadButton::kX, t_.background_another}, {PadButton::kB, t_.close}};
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    for (int k = 0; k < 3; ++k) {
      // Choose and Close beside each other, "Choose another picture" under them.
      const float x = inner.Min.x + (k == 2 ? inner.GetWidth() * 0.5f : 0.0f);
      const float cy = line + Px(32.0f) + (k == 1 ? Px(48.0f) : 0.0f);
      const float w = KeyWidth(keys[k].key, KeyStyle::kHint, 30.0f) + Px(12.0f) + MeasureText(kKey, keys[k].label).x;
      const ImRect hit(ImVec2(x - Px(4.0f), cy - Px(19.0f)), ImVec2(x + w + Px(6.0f), cy + Px(19.0f)));
      ImGui::PushID(k);
      const ItemState key = Item("##key", hit);
      ImGui::PopID();
      if (key.hovered) FillRect(hit, Hex(0xFFFFFF, 10), 10.0f);
      DrawKey(keys[k].key, x, cy, KeyStyle::kHint, 30.0f);
      LabelMid(kKey, x + KeyWidth(keys[k].key, KeyStyle::kHint, 30.0f) + Px(12.0f), cy, col::kText, keys[k].label);
      if (key.pressed) {
        if (k == 0) ChooseBackground(shown);
        if (k == 1) BrowseBackground();
        if (k == 2) state.close = true;
      }
    }
    ImGui::PopItemFlag();
  }
  if (!first && ButtonPressed(PadButton::kX)) BrowseBackground();
  if (!first && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))) {
    state.close = true;
  }
  if (state.close) {
    CloseBackgrounds();
    ImGui::CloseCurrentPopup();
    if (settings_row_focus_) RequestFocus(settings_row_focus_, gamepad_used_ || SDL_HasGamepad());
  }
  ImGui::EndPopup();
  ImGui::PopStyleVar(4);
}

ImVec2 App::BackgroundFocus(const std::string& background) {
  if (background == kOwn) return kOwnFocus;
  const int art = ArtOf(background);
  if (art < 0) return kOriginalFocus;
  return ImVec2(kArt[size_t(art)].focus_x, kArt[size_t(art)].focus_y);
}

}  // namespace launcher
