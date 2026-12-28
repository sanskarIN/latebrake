"""Source-only binding checks for the desktop Canvas main-menu dashboard.

Standalone C++ tests cover policy and geometry. These checks do not run Unreal,
draw a frame, or qualify an actual input device.
"""

from pathlib import Path
import re
import unittest


SOURCE = Path(__file__).resolve().parents[2] / "Source" / "Latebrake"
NON_CODE = re.compile(
    r"""//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'""", re.DOTALL
)


def source(path):
    text = (SOURCE / path).read_text(encoding="utf-8")
    # Keep source offsets and line breaks, but ignore braces and names that
    # appear only in a comment or caption.
    return NON_CODE.sub(
        lambda match: "".join("\n" if c == "\n" else " " for c in match[0]), text
    )


def compact(code):
    return re.sub(r"\s+", "", code)


def block_at(code, opening):
    depth = 0
    for pos in range(opening, len(code)):
        if code[pos] == "{":
            depth += 1
        elif code[pos] == "}":
            depth -= 1
            if not depth:
                return code[opening + 1:pos]
    raise AssertionError("Could not find the closing brace of the C++ binding")


def function(code, name):
    match = re.search(r"\b" + re.escape(name)
                      + r"\s*\([^;{}]*\)\s*(?:const\s*)?(?:noexcept\s*)?\{", code)
    if not match:
        raise AssertionError("Missing production function: " + name)
    return block_at(code, match.end() - 1)


class MainMenuDashboardBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.hud = source("Private/UI/LatebrakeRaceHUD.cpp")
        cls.pawn = source("Private/Vehicles/LatebrakeCarPawn.cpp")
        cls.mode = source("Private/Game/LatebrakeRaceGameMode.cpp")
        cls.mode_header = source("Public/Game/LatebrakeRaceGameMode.h")
        cls.policy = source("Public/UI/MainMenuDashboard.h")
        cls.navigation = source("Public/UI/MenuNavigation.h")

    def ordered(self, code, markers, contract):
        text = compact(code)
        cursor = 0
        for marker in markers:
            token = compact(marker)
            offset = text.find(token, cursor)
            self.assertNotEqual(offset, -1, f"{contract}: missing or out of order: {marker}")
            cursor = offset + len(token)

    def test_hud_publishes_the_rendered_card_presentation(self):
        body = function(self.hud, "ALatebrakeRaceHUD::DrawHUD")
        self.ordered(body, (
            "MainDashboard = {};", "MainDashboardPawn.Reset();",
            "CalculateMainMenuDashboardLayout(",
            "Dashboard.Valid && Snapshot.AllowsNavigation()",
            "CanvasWidth == ViewportWidth && CanvasHeight == ViewportHeight",
            "if (bAllTitlesFit)", "PanelRect(Card.Bounds,",
            "MainDashboard.Rendered[Index] = true;",
            "MainDashboard.Layout = Dashboard;", "MainDashboard.Snapshot = Snapshot;",
            "MainDashboard.Valid = true;", "MainDashboardPawn = PlayerOwner->GetPawn();",
        ), "Only an actually drawn, measured dashboard may be clickable")
        self.assertIn("Dashboard.ReservedRows", body, "Card layout must reserve menu detail space")

    def test_click_rechecks_live_viewport_revision_focus_and_pawn(self):
        context = function(self.hud, "ALatebrakeRaceHUD::ReadMainMenuInputSnapshot")
        self.ordered(context, (
            "PlayerOwner->GetViewportSize(Width, Height)",
            "Mode->IsMenuOpen()", "Mode->GetMenuPage()",
            "PlayerOwner->IsLocalController()",
            "MainDashboardPawn.IsValid()",
            "MainDashboardPawn.Get() == PlayerOwner->GetPawn()",
            "MainDashboardPawn.Get() == InputPawn",
            "Mode->HasLocalPlayerDriver()", "Mode->IsFocusLossGuardActive()",
            "Mode->GetMenuPresentationRevision()", "MainMenuFocus",
        ), "Both input routes must revalidate live context and the originating pawn")
        body = function(self.hud, "ALatebrakeRaceHUD::HitTestMainMenuDashboard")
        self.ordered(body, (
            "ReadMainMenuInputSnapshot(InputPawn, Width, Height)",
            "OutRevision = MainDashboard.Snapshot.Revision;",
            "HitPresentedMainMenuDashboard(MainDashboard, Current, Width, Height, x, y)",
        ), "Card clicks must use the live context and the actual presentation")
        self.assertNotIn("CalculateMainMenuDashboardLayout", body,
                         "A click must not synthesize a presentation from fresh geometry")
        hit = function(self.policy, "HitPresentedMainMenuDashboard")
        self.ordered(hit, (
            "presented.Layout.Panel.Contains(x,y)", "presented.Snapshot!=current",
            "width!=presented.Layout.Width", "height!=presented.Layout.Height",
            "return {true,MenuPage::Closed}", "presented.Rendered[i]?card.Destination",
        ), "Stale and undrawn cards must not navigate")

    def test_consumed_card_click_cannot_fall_through_to_dock(self):
        body = function(self.pawn, "ALatebrakeCarPawn::MenuMousePressed")
        self.ordered(body, (
            "#if !PLATFORM_ANDROID", "PC->IsLocalController()",
            "PC->GetMousePosition(MouseX, MouseY)",
            "Hud->HitTestMainMenuDashboard(MouseX, MouseY, this, DashboardRevision)",
            "if (DashboardHit.Consumed)",
            "Hud->HitTestMenuMouse(",
        ), "The local desktop card route must run before the legacy dock")
        consumed = re.search(r"if\s*\(\s*DashboardHit\.Consumed\s*\)\s*\{", body)
        self.assertIsNotNone(consumed, "Missing a dedicated consumed-hit branch")
        branch = block_at(body, consumed.end() - 1)
        self.ordered(branch, (
            "ClearDriverInputs();", "DashboardHit.Destination != latebrake::MenuPage::Closed",
            "Mode->NavigateFromMainMenu(DashboardHit.Destination, DashboardRevision);",
            "return;",
        ), "Consumed stale hits must return without selecting, while valid cards navigate only")
        self.assertRegex(branch, r"return\s*;\s*$",
                         "Consumed-hit exit must be unconditional, including stale or blank cards")
        self.assertNotRegex(branch, r"\b(?:MenuActivate|ToggleMenu|HitTestMenuMouse)\s*\(",
                            "The consumed card route may not run a dock action")

    def test_card_destination_is_revision_checked_navigation_only(self):
        body = function(self.mode, "ALatebrakeRaceGameMode::NavigateFromMainMenu")
        self.ordered(body, (
            "Menu.Current() != latebrake::MenuPage::Main", "Menu.Revision() != PresentedRevision",
            "!HasLocalPlayerDriver()", "IsFocusLossGuardActive()",
            "Destination <= latebrake::MenuPage::Main", "Destination > latebrake::MenuPage::Profile",
            "return false;", "Menu.Open(Destination);", "return true;",
        ), "A stale or out-of-range page may not navigate")
        self.assertNotRegex(
            body,
            r"\b(?:MenuActivate|SelectRaceEvent|RestartRace|StartCareerEvent|CloseMenuForRace"
            r"|SetGamePaused|ToggleMenu|SaveRecords|EarnCredits)\s*\(",
            "A dashboard card must not start, resume, purchase, or save",
        )

    def test_revision_tracks_menu_transitions_and_compact_touch_keep_fallback(self):
        setter = function(self.navigation, "SetPage")
        self.ordered(setter, ("Page = next;", "InvalidatePresentation();"),
                     "A page transition must invalidate existing card hits")
        forwarding = function(self.mode_header, "GetMenuPresentationRevision")
        self.assertIn("returnMenu.Revision();", compact(forwarding),
                      "HUD revision must come from the same MenuNavigation instance")
        layout = compact(function(self.policy, "CalculateMainMenuDashboardLayout"))
        for guard in ("page!=MenuPage::Main", "touch", "hud.Compact"):
            self.assertIn(guard, layout.split("return{};", 1)[0],
                          f"Dashboard fallback must reject {guard} before layout")
        activate = function(self.mode, "ALatebrakeRaceGameMode::MenuActivate")
        legacy = re.search(r"if\s*\(\s*Page\s*==\s*latebrake::MenuPage::Main\s*\)\s*\{", activate)
        self.assertIsNotNone(legacy, "Main must keep its legacy Quick Race activation")
        self.assertIn("Menu.Open(latebrake::MenuPage::QuickRace);",
                      compact(block_at(activate, legacy.end() - 1)),
                      "The legacy Main activation must navigate to Quick Race, not start it")


    def test_keyboard_selection_waits_for_the_focused_card_to_be_drawn(self):
        body = function(self.hud, "ALatebrakeRaceHUD::SelectFocusedMainMenuCard")
        self.ordered(body, (
            "ReadMainMenuInputSnapshot(InputPawn, Width, Height)",
            "!Current.MenuOpen || Current.Page != latebrake::MenuPage::Main",
            "!Current.AllowsNavigation() || MainMenuFrameSnapshot != Current",
            "MainMenuFrameWidth != Width || MainMenuFrameHeight != Height",
            "return {true, latebrake::MenuPage::Closed};",
            "if (!MainDashboard.Valid) return {};",
            "MainDashboard.Snapshot != Current",
            "MainDashboard.Layout.Width != Width || MainDashboard.Layout.Height != Height",
            "!MainDashboard.Rendered[static_cast<std::size_t>(Current.Focused)]",
            "return {true, latebrake::MenuPage::Closed};",
            "OutRevision = MainDashboard.Snapshot.Revision;",
            "MainMenuFocusDestination(Current.Focused)",
        ), "An unseen, stale or undrawn focus must consume Select without navigating")
        advance = function(self.hud, "ALatebrakeRaceHUD::TryAdvanceMainMenuFocus")
        self.ordered(advance, (
            "SelectFocusedMainMenuCard(InputPawn, IgnoredRevision)",
            "Input.Destination != latebrake::MenuPage::Closed",
            "AdvanceMainMenuFocus(MainMenuFocus, Direction)", "return Input.Consumed;",
        ), "Focus movement must reuse presentation admission and only advance visible focus")
        draw = function(self.hud, "ALatebrakeRaceHUD::DrawHUD")
        self.ordered(draw, (
            "MainMenuFrameSnapshot = {};",
            "MainMenuFocusRevision != MenuRevision || MainMenuFocusPawn.Get() != Car",
            "MainMenuFocus = 0;",
            "MenuRevision, MainMenuFocus",
            "static_cast<int>(Index) == Snapshot.Focused",
            "MainDashboard.Rendered[Index] = true;",
            "MainDashboard.Valid = true;", "MainMenuFrameSnapshot = Snapshot;",
        ), "The rendered focus must be visible, tracked by revision/pawn, and published after draw")

    def test_input_aliases_share_focused_activation_and_preserve_other_actions(self):
        for name, direction in (("MenuDetailsNext", 1), ("MenuDetailsPrevious", -1)):
            self.ordered(function(self.pawn, "ALatebrakeCarPawn::" + name), (
                f"!Hud->TryAdvanceMainMenuFocus(this, {direction})",
                f"Hud->ScrollMenuDetails({direction})",
            ), f"{name} must retain detail scrolling outside the dashboard")
        self.ordered(function(self.pawn, "ALatebrakeCarPawn::CareerNext"), (
            "Mode->GetMenuPage() == latebrake::MenuPage::Main",
            "Hud->TryAdvanceMainMenuFocus(this, 1)", "Mode->CycleCareerEvent()",
        ), "Browse moves dashboard focus without changing legacy race browsing")
        activate = function(self.pawn, "ALatebrakeCarPawn::MenuActivate")
        self.ordered(activate, (
            "Mode->GetMenuPage() == latebrake::MenuPage::Main",
            "Hud->SelectFocusedMainMenuCard(this, DashboardRevision)",
            "if (DashboardHit.Consumed)", "Mode->NavigateFromMainMenu(",
            "return;", "Mode->MenuActivate()",
        ), "Enter/controller selection must use the card route before legacy activation")
        self.ordered(function(self.pawn, "ALatebrakeCarPawn::CareerStart"), (
            "if (Mode->IsMenuOpen()) MenuActivate();",
            "else Mode->StartCareerEvent(",
        ), "CareerStart must use dashboard Select only while a menu is open")
        click = function(self.pawn, "ALatebrakeCarPawn::MenuMousePressed")
        self.ordered(click, (
            "case latebrake::DesktopMenuMouseAction::Activate:",
            "Mode->GetMenuPage() == latebrake::MenuPage::Main",
            "MenuActivate();", "else Mode->MenuActivate();",
        ), "The dock Select action must use the same Main focus route")
        for name in ("MenuNext", "MenuPrevious"):
            body = function(self.pawn, "ALatebrakeCarPawn::" + name)
            self.assertIn(f"Mode->{name}()", compact(body), "Page navigation must remain direct")
            self.assertNotIn("TryAdvanceMainMenuFocus", body,
                             "PageUp/PageDown must not become dashboard focus movement")


if __name__ == "__main__":
    unittest.main()
