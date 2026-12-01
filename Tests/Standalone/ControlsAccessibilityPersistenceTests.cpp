#include "Controls/ControlProfileTransaction.h"
#include "Controls/ControlImportPolicy.h"
#include "Controls/ControlPresetCatalog.h"
#include "Controls/ControlProfileBackup.h"
#include "Controls/ControlUserGuidance.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* m){if(!ok){std::cerr<<"ControlsAccessibilityPersistence FAIL: "<<m<<'\n';std::exit(EXIT_FAILURE);}}

static void AccessibilityPresetsAndSafeArea()
{
    const auto reduced=PresetOptions(AccessibilityPreset::ReducedMotion);
    Check(reduced.Valid()&&reduced.CameraShakeScale==0.0&&reduced.CameraFovMotionScale==0.0&&reduced.ReduceFlashing,"reduced-motion preset removes optional motion effects");
    Check(DetectPreset(reduced)==AccessibilityPreset::ReducedMotion,"preset detection round-trips exact reduced-motion settings");
    AccessibilityOptions invalid=reduced;invalid.HudScale=99.0;invalid.RumbleScale=-4.0;
    std::uint32_t mask=0;const auto safe=SanitizeAccessibility(invalid,&mask);
    Check(safe.Valid()&&safe.HudScale==2.0&&safe.RumbleScale==0.0&&mask!=0,"invalid accessibility magnitudes clamp to supported bounds");
    const auto area=ReviewSafeArea({0.0,0.0,1.0,1.0},PresetOptions(AccessibilityPreset::HighReadability));
    Check(area.Valid&&area.Readable&&area.Clamped,"safe area applies readability insets");
    const auto budget=BuildReadabilityBudget(area,PresetOptions(AccessibilityPreset::HighReadability),30);
    Check(budget.Valid&&budget.RecommendedVisibleRows>0&&budget.RequiresPaging,"readability budget requests paging when rows exceed visual budget");
}

static void PersistenceRoundTripAndTamperDetection()
{
    auto profile=BuildDefaultPersistedProfile();
    profile.GamepadAxes.Steering.Validated=true;
    const auto text=SerializeProfile(profile);
    Check(!text.empty(),"profile serializes");
    auto load=ParseProfile(text);
    Check(load.Valid&&SerializeProfile(load.Profile)==text,"serialized profile round-trips deterministically");
    std::string tampered=text;
    const auto pos=tampered.find("access.hud_scale=");Check(pos!=std::string::npos,"tamper field exists");
    const auto value=pos+std::string("access.hud_scale=").size();tampered[value]='9';
    auto broken=ParseProfile(tampered);
    Check(!broken.Valid&&broken.Fault==ProfileLoadFault::ChecksumMismatch,"checksum catches profile content tampering");
    const auto share=BuildProfileShareCode(profile);
    Check(share.Valid&&!share.AuthorizesImport&&!share.ContainsPersonalData&&!share.ContainsBindings,"share code is a fingerprint only, not executable configuration");
    const auto decoded=DecodeProfileShareCode(std::string_view(share.Text.data(),23));
    Check(decoded.Valid&&SameProfileFingerprint(share,decoded),"share fingerprint decodes and verifies checksum");
}

static void ImportAndMigration()
{
    auto old=BuildDefaultPersistedProfile();
    old.Identity.Version=2;
    const auto encoded=SerializeProfile(old);
    auto review=ReviewImport(encoded);
    Check(review.Valid&&review.Decision==ImportDecision::AcceptAfterMigration&&review.Candidate.Identity.Version==CurrentControlProfileVersion,"v2 profile migrates through explicit import policy");
    Check(review.Candidate.Imported,"import policy marks migrated profile provenance");
}

static void TransactionAndBackups()
{
    auto profile=BuildDefaultPersistedProfile();
    ProfileBackupRing backups;
    Check(backups.Capture(profile,1.0),"profile backup captures deterministic snapshot");
    ControlProfileTransaction tx;
    Check(tx.Begin(profile),"profile transaction begins");
    auto access=profile.Accessibility;access.HighContrastUi=true;access.HudScale=1.25;
    Check(tx.SetAccessibility(access)&&tx.Rename("Accessible Track"),"transaction mutates working copy only");
    const auto preview=tx.Preview();
    Check(preview.Valid&&preview.Diff.Valid&&preview.SafeToCommit,"transaction preview validates complete profile");
    const auto expected=profile.ContentRevision;
    Check(tx.Commit(profile,expected),"transaction commits against expected revision");
    Check(profile.Identity.Name=="Accessible Track"&&profile.Accessibility.HighContrastUi,"committed settings applied");
    const auto restored=backups.Restore();
    Check(restored.Valid&&restored.Profile.Identity.Name!="Accessible Track","backup restores pre-transaction state");
}

static void PresetCatalogAndGuidance()
{
    auto profile=BuildPreset(ControlPresetId::AccessibilityLowDexterity);
    Check(profile.Valid()&&profile.Accessibility.HoldToToggle&&profile.Accessibility.SteeringAssist>0.0,"low-dexterity preset applies assist and toggle preferences");
    const auto closest=ClosestPreset(profile);
    Check(closest.Valid&&closest.Id==ControlPresetId::AccessibilityLowDexterity&&closest.Exact,"exact preset is recognized");
    ReadinessEvidence evidence{true,true,true,false,false,false,false,false};
    const auto readiness=ReviewControlReadiness(profile,evidence);
    Check(readiness.Valid&&readiness.PortableReady&&!readiness.RuntimeQualified,"portable readiness does not imply native runtime qualification");
    const auto guidance=BuildGuidance(readiness,profile);
    Check(guidance.Valid&&guidance.Required>=1,"guidance requests native adapter testing after portable readiness");
}

int main(){AccessibilityPresetsAndSafeArea();PersistenceRoundTripAndTamperDetection();ImportAndMigration();TransactionAndBackups();PresetCatalogAndGuidance();std::cout<<"ControlsAccessibilityPersistence OK\n";}
