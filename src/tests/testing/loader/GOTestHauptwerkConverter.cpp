/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestHauptwerkConverter.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

#include <wx/filename.h>

#include "loader/hauptwerk/GOHauptwerkAttributeDict.h"
#include "loader/hauptwerk/GOHauptwerkConverter.h"
#include "loader/hauptwerk/GOHauptwerkObjects.h"

#include "GOBuffer.h"
#include "GOCompress.h"
#include "GOTestHauptwerkLoading.h"
#include "GOTestScope.h"
#include "GOWaveLoop.h"
#include "testing/sound/GOTestWaveFileBuilder.h"

namespace {

using OdfContent = GOHauptwerkConverter::OdfContent;

/** One object of a synthetic Hauptwerk organ definition */
struct FixtureObject {
  std::string type;
  std::vector<std::pair<std::string, std::string>> attrs;
};

using Fixture = std::vector<FixtureObject>;

/** The values Hauptwerk omits in the compact format */
struct OmittedDefault {
  const char *type;
  const char *name;
  const char *value;
};

const OmittedDefault OMITTED_DEFAULTS[] = {
  {"KeyAction", "MIDINoteNumOfFirstSourceKey", "36"},
  {"KeyAction", "NumberOfKeys", "61"},
  {"Switch", "Clickable", "N"},
  {"Pipe_SoundEngine01_ReleaseSample", "ReleaseCrossfadeLengthMs", "45"},
  {"Sample", "Pitch_SpecificationMethodCode", "1"},
};

const char *const PACKAGE_DIR = "OrganInstallationPackages/000123";

/** A 1x1 PNG image */
const uint8_t PNG_1X1[]
  = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
     0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
     0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00, 0x00, 0x00,
     0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00,
     0x05, 0x00, 0x01, 0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49,
     0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

bool is_omitted_default(
  const std::string &type, const std::string &name, const std::string &value) {
  bool isOmitted = false;

  for (const OmittedDefault &def : OMITTED_DEFAULTS)
    isOmitted = isOmitted
      || (type == def.type && name == def.name && value == def.value);
  return isOmitted;
}

/** @return the integer >= 10 in the scientific notation, as 1.27e+2 */
std::string to_scientific(const std::string &value) {
  bool isInteger = value.size() >= 2 && value[0] != '0';
  std::string res = value;

  for (char c : value)
    isInteger = isInteger && std::isdigit((unsigned char)c);
  if (isInteger) {
    std::string mantissa = value.substr(1);

    while (!mantissa.empty() && mantissa.back() == '0')
      mantissa.pop_back();
    res = value.substr(0, 1) + (mantissa.empty() ? "" : "." + mantissa) + "e+"
      + std::to_string(value.size() - 1);
  }
  return res;
}

/** @return the short element name of the compact format or the full name */
std::string to_compact_tag(const std::string &type, const std::string &name) {
  const GOHauptwerkAttributeDict::Type *pType
    = GOHauptwerkAttributeDict::findType(type);
  std::string tag = name;

  if (pType)
    for (unsigned tagI = 0; tagI < pType->nTags; tagI++)
      if (name == pType->tags[tagI].name)
        tag = pType->tags[tagI].tag;
  return tag;
}

/**
 * @return the XML of a Hauptwerk organ definition. The compact format uses
 *   the short element names, omits the default values and writes the numbers
 *   in the scientific notation.
 */
std::string make_xml(
  const Fixture &objects,
  bool isCompact,
  const std::string &fileFormat = "Organ") {
  std::vector<std::string> types;
  std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<Hauptwerk FileFormat=\""
    + fileFormat + "\" FileFormatVersion=\"4.20000\">\n";

  for (const FixtureObject &obj : objects)
    if (std::find(types.begin(), types.end(), obj.type) == types.end())
      types.push_back(obj.type);
  for (const std::string &type : types) {
    xml += "<ObjectList ObjectType=\"" + type + "\">\n";
    for (const FixtureObject &obj : objects)
      if (obj.type == type) {
        const std::string objTag = isCompact ? "o" : type;

        xml += "<" + objTag + ">";
        for (const auto &attr : obj.attrs)
          if (
            !isCompact || !is_omitted_default(type, attr.first, attr.second)) {
            const std::string tag
              = isCompact ? to_compact_tag(type, attr.first) : attr.first;

            xml += "<" + tag + ">"
              + (isCompact ? to_scientific(attr.second) : attr.second) + "</"
              + tag + ">";
          }
        xml += "</" + objTag + ">\n";
      }
    xml += "</ObjectList>\n";
  }
  return xml + "</Hauptwerk>\n";
}

/** The synthetic organ */
Fixture make_test_organ(const std::string &principalSampleFile) {
  Fixture objects = {
    {"_General",
     {{"Identification_Name", "Test Organ"},
      {"OrganInfo_Location", "Test Church"},
      {"OrganInfo_InstallationPackageID", "123"},
      {"SpecialObjects_DefaultDisplayPageID", "1"},
      {"AudioEngine_BasePitchHz", "440"}}},
    {"RequiredInstallationPackage",
     {{"InstallationPackageID", "123"},
      {"Name", "Test package"},
      {"SupplierName", "Test supplier"}}},
    {"DisplayPage", {{"PageID", "1"}, {"Name", "Console"}}},
    {"ImageSet",
     {{"ImageSetID", "1"},
      {"Name", "Drawstop"},
      {"InstallationPackageID", "123"},
      {"ImageWidthPixels", "40"},
      {"ImageHeightPixels", "40"}}},
    {"ImageSet",
     {{"ImageSetID", "2"},
      {"Name", "Swell shoe"},
      {"InstallationPackageID", "123"},
      {"ImageWidthPixels", "30"},
      {"ImageHeightPixels", "60"}}},
    {"ImageSetElement",
     {{"ImageSetID", "1"},
      {"ImageIndexWithinSet", "1"},
      {"BitmapFilename", "images\\STOP_off.png"}}},
    {"ImageSetElement",
     {{"ImageSetID", "1"},
      {"ImageIndexWithinSet", "2"},
      {"BitmapFilename", "images\\stop_on.png"}}},
    {"ImageSetElement",
     {{"ImageSetID", "2"},
      {"ImageIndexWithinSet", "1"},
      {"BitmapFilename", "images/swell1.png"}}},
    {"ImageSetElement",
     {{"ImageSetID", "2"},
      {"ImageIndexWithinSet", "2"},
      {"BitmapFilename", "images/swell2.png"}}},
    {"ImageSetElement",
     {{"ImageSetID", "2"},
      {"ImageIndexWithinSet", "3"},
      {"BitmapFilename", "images/swell3.png"}}},
    {"ImageSetInstance",
     {{"ImageSetInstanceID", "1"},
      {"Name", "Principal"},
      {"DisplayPageID", "1"},
      {"ImageSetID", "1"},
      {"LeftXPosPixels", "10"},
      {"TopYPosPixels", "20"}}},
    {"ImageSetInstance",
     {{"ImageSetInstanceID", "2"},
      {"Name", "Coupler"},
      {"DisplayPageID", "1"},
      {"ImageSetID", "1"},
      {"LeftXPosPixels", "60"},
      {"TopYPosPixels", "20"}}},
    {"ImageSetInstance",
     {{"ImageSetInstanceID", "3"},
      {"Name", "Tutti"},
      {"DisplayPageID", "1"},
      {"ImageSetID", "1"},
      {"LeftXPosPixels", "110"},
      {"TopYPosPixels", "20"}}},
    {"ImageSetInstance",
     {{"ImageSetInstanceID", "4"},
      {"Name", "Swell"},
      {"DisplayPageID", "1"},
      {"ImageSetID", "2"},
      {"LeftXPosPixels", "200"},
      {"TopYPosPixels", "100"}}},
    {"Division", {{"DivisionID", "1"}, {"Name", "Great"}}},
    {"Division", {{"DivisionID", "2"}, {"Name", "Pedal"}}},
    {"Keyboard",
     {{"KeyboardID", "1"},
      {"Name", "Great keyboard"},
      {"DefaultInputOutputKeyboardAsgnCode", "2"},
      {"Hint_PrimaryAssociatedDivisionID", "1"},
      {"KeyGen_MIDINoteNumberOfFirstKey", "60"},
      {"KeyGen_NumberOfKeys", "4"}}},
    {"Keyboard",
     {{"KeyboardID", "2"},
      {"Name", "Pedal keyboard"},
      {"DefaultInputOutputKeyboardAsgnCode", "1"},
      {"Hint_PrimaryAssociatedDivisionID", "2"},
      {"KeyGen_MIDINoteNumberOfFirstKey", "60"},
      {"KeyGen_NumberOfKeys", "4"}}},
    {"Switch",
     {{"SwitchID", "10"},
      {"Name", "Principal 8"},
      {"Clickable", "Y"},
      {"Latching", "Y"},
      {"DefaultToEngaged", "N"},
      {"Disp_ImageSetInstanceID", "1"},
      {"Disp_ImageSetIndexDisengaged", "1"},
      {"Disp_ImageSetIndexEngaged", "2"}}},
    {"Switch",
     {{"SwitchID", "20"},
      {"Name", "Great to Pedal"},
      {"Clickable", "Y"},
      {"Latching", "Y"},
      {"Disp_ImageSetInstanceID", "2"}}},
    {"Switch",
     {{"SwitchID", "30"},
      {"Name", "Tutti"},
      {"Clickable", "Y"},
      {"Latching", "Y"},
      {"Disp_ImageSetInstanceID", "3"}}},
    {"SwitchLinkage",
     {{"SourceSwitchID", "30"},
      {"DestSwitchID", "10"},
      {"EngageLinkActionCode", "1"},
      {"DisengageLinkActionCode", "2"}}},
    {"KeyAction",
     {{"SourceKeyboardID", "2"},
      {"DestDivisionID", "1"},
      {"ConditionSwitchID", "20"},
      {"Name", "Great to Pedal"},
      {"MIDINoteNumOfFirstSourceKey", "36"},
      {"NumberOfKeys", "61"},
      {"ActionTypeCode", "1"},
      {"ActionEffectCode", "1"}}},
    {"Stop",
     {{"StopID", "1"},
      {"Name", "Principal 8"},
      {"DivisionID", "1"},
      {"ControllingSwitchID", "10"}}},
    {"Rank", {{"RankID", "1"}, {"Name", "Principal"}}},
    {"StopRank",
     {{"StopID", "1"},
      {"RankID", "1"},
      {"MIDINoteNumOfFirstMappedDivisionInputNode", "60"},
      {"NumberOfMappedDivisionInputNodes", "4"},
      {"MIDINoteNumIncrementFromDivisionToRank", "0"},
      {"ActionTypeCode", "1"},
      {"ActionEffectCode", "1"}}},
    {"WindCompartment", {{"WindCompartmentID", "1"}, {"Name", "Main wind"}}},
    {"ContinuousControl",
     {{"ControlID", "1"},
      {"Name", "Swell pedal"},
      {"ImageSetInstanceID", "4"},
      {"Clickable", "Y"}}},
    {"Enclosure",
     {{"EnclosureID", "1"},
      {"Name", "Swell box"},
      {"ShutterPositionContinuousControlID", "1"}}},
    {"EnclosurePipe", {{"EnclosureID", "1"}, {"PipeID", "1"}}},
    {"Sample",
     {{"SampleID", "1"},
      {"InstallationPackageID", "123"},
      // the case does not match the file name
      {"SampleFilename", principalSampleFile},
      {"Pitch_SpecificationMethodCode", "1"}}},
    {"Sample",
     {{"SampleID", "2"},
      {"InstallationPackageID", "123"},
      {"SampleFilename", "Pipes/Principal/063.wav"},
      {"Pitch_SpecificationMethodCode", "0"}}},
    {"Sample",
     {{"SampleID", "3"},
      {"InstallationPackageID", "123"},
      {"SampleFilename", "Pipes\\Principal\\rel060.wav"},
      {"Pitch_SpecificationMethodCode", "1"}}},
    {"Sample",
     {{"SampleID", "4"},
      {"InstallationPackageID", "123"},
      {"SampleFilename", "Pipes\\Principal\\rel060long.wav"},
      {"Pitch_SpecificationMethodCode", "1"}}},
  };
  // the pipes 60, 61 and 63: 62 is missing, 61 borrows the sample of 60
  const char *const notes[] = {"60", "61", "63"};

  for (unsigned pipeI = 0; pipeI < 3; pipeI++) {
    const std::string id = std::to_string(pipeI + 1);

    objects.push_back(
      {"Pipe_SoundEngine01",
       {{"PipeID", id},
        {"RankID", "1"},
        {"NormalMIDINoteNumber", notes[pipeI]},
        {"WindSupply_SourceWindCompartmentID", "1"},
        {"Pitch_Tempered_RankBasePitch64ftHarmonicNum", "8"}}});

    FixtureObject layer
      = {"Pipe_SoundEngine01_Layer", {{"LayerID", id}, {"PipeID", id}}};

    if (pipeI == 0)
      layer.attrs.push_back({"AmpLvl_LevelAdjustDecibels", "-3"});
    objects.push_back(layer);
    objects.push_back(
      {"Pipe_SoundEngine01_AttackSample",
       {{"UniqueID", id},
        {"LayerID", id},
        {"SampleID", pipeI == 2 ? "2" : "1"}}});
    objects.push_back(
      {"Pipe_SoundEngine01_ReleaseSample",
       {{"UniqueID", id},
        {"LayerID", id},
        {"SampleID", "3"},
        {"ReleaseSelCriteria_LatestKeyReleaseTimeMs", "200"},
        {"ReleaseCrossfadeLengthMs", "45"}}});
  }
  objects.push_back(
    {"Pipe_SoundEngine01_ReleaseSample",
     {{"UniqueID", "4"},
      {"LayerID", "1"},
      {"SampleID", "4"},
      {"ReleaseSelCriteria_LatestKeyReleaseTimeMs", "99999"},
      {"ReleaseCrossfadeLengthMs", "45"}}});
  return objects;
}

std::string get(
  const OdfContent &content, const char *section, const char *key) {
  std::string value = "<none>";
  auto itSection = content.find(wxString(section));

  if (itSection != content.end()) {
    auto itKey = itSection->second.find(wxString(key));

    if (itKey != itSection->second.end())
      value = itKey->second.ToStdString(wxConvUTF8);
  }
  return value;
}

void write_file(const wxString &path, const void *pData, size_t size) {
  wxFileName::Mkdir(
    wxFileName(path).GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);

  std::ofstream file(path.ToStdString(), std::ios::binary);

  file.write((const char *)pData, size);
}

void write_text_file(const wxString &path, const std::string &text) {
  write_file(path, text.data(), text.size());
}

/** Writes a short 16 bit mono wave file with or without a loop */
void write_wav(const wxString &path, bool hasLoop) {
  const unsigned nFrames = 4800;
  std::vector<int16_t> samples(nFrames);
  const GOWaveLoop loop = {1000, nFrames - 1};

  for (unsigned frameI = 0; frameI < nFrames; frameI++)
    samples[frameI]
      = (int16_t)(8000 * std::sin(2 * M_PI * 261.63 * frameI / 48000));
  wxFileName::Mkdir(
    wxFileName(path).GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  GOTestWaveFileBuilder::writeWavFile(
    path, false, 16, 1, samples.data(), nFrames, hasLoop ? &loop : nullptr);
}

OdfContent convert(const std::string &xml, const wxString &odfPath) {
  GOHauptwerkConverter converter;

  converter.Convert(xml, odfPath);
  return converter.GetContent();
}

/** @return the message of the exception thrown by fConvert or "" */
template <class F> std::string get_error(F fConvert) {
  std::string error;

  try {
    fConvert();
  } catch (const wxString &e) {
    error = e.ToStdString(wxConvUTF8);
  }
  return error;
}

} // namespace

bool GOTestHauptwerkConverter::setUp() {
  m_DirTemplate = "./GOTestHauptwerkXXXXXX";
  m_dir
    = wxFileName(wxString::FromUTF8(mkdtemp(&m_DirTemplate[0]))).GetFullPath();
  {
    wxFileName absDir(m_dir);

    absDir.MakeAbsolute();
    m_dir = absDir.GetFullPath();
  }
  WriteSampleSetFiles();
  return GOTest::setUp();
}

bool GOTestHauptwerkConverter::tearDown() {
  std::filesystem::remove_all(m_dir.ToStdString());
  return GOTest::tearDown();
}

void GOTestHauptwerkConverter::WriteSampleSetFiles() {
  const wxString packageDir = m_dir + wxT("/") + PACKAGE_DIR;

  write_wav(packageDir + wxT("/Pipes/Principal/060.wav"), true);
  write_wav(packageDir + wxT("/Pipes/Principal/063.wav"), true);
  write_wav(packageDir + wxT("/Pipes/Principal/rel060.wav"), false);
  write_wav(packageDir + wxT("/Pipes/Principal/rel060long.wav"), false);
  for (const char *image :
       {"stop_off.png",
        "stop_on.png",
        "swell1.png",
        "swell2.png",
        "swell3.png"})
    write_file(packageDir + wxT("/Images/") + image, PNG_1X1, sizeof(PNG_1X1));
  wxFileName::Mkdir(
    m_dir + wxT("/OrganDefinitions"), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
}

wxString GOTestHauptwerkConverter::GetOdfPath(const wxString &name) const {
  return m_dir + wxT("/OrganDefinitions/") + name;
}

void GOTestHauptwerkConverter::run() {
  try {
    GO_RUN_TEST(TestOdfPath())
    GO_RUN_TEST(TestExpandedFormat())
    GO_RUN_TEST(TestCompactFormatIsEquivalent())
    GO_RUN_TEST(TestCompactFormatDefaults())
    GO_RUN_TEST(TestScientificNotation())
    GO_RUN_TEST(TestEncryptedSampleSet())
    GO_RUN_TEST(TestInvalidFiles())
    GO_RUN_TEST(TestCompressedFile())
    GO_RUN_TEST(TestLoadInGrandOrgue())
  } catch (const wxString &e) {
    throw GOTestException(
      std::string("Unexpected wxString exception: ")
      + e.ToStdString(wxConvUTF8));
  }
}

void GOTestHauptwerkConverter::TestOdfPath() {
  GOAssert(
    GOHauptwerkConverter::isHauptwerkOdfPath(wxT("/a/B.Organ_Hauptwerk_xml")),
    "*.Organ_Hauptwerk_xml should be a Hauptwerk ODF");
  GOAssert(
    GOHauptwerkConverter::isHauptwerkOdfPath(wxT("/a/B.organ_hauptwerk_XML")),
    "The extension should be case insensitive");
  GOAssert(
    GOHauptwerkConverter::isHauptwerkOdfPath(wxT("B.Organ.Hauptwerk.xml")),
    "*.Organ.Hauptwerk.xml should be a Hauptwerk ODF");
  GOAssert(
    !GOHauptwerkConverter::isHauptwerkOdfPath(wxT("B.organ")),
    "*.organ should not be a Hauptwerk ODF");
}

void GOTestHauptwerkConverter::TestExpandedFormat() {
  const OdfContent content = convert(
    make_xml(make_test_organ("pipes\\principal\\060.WAV"), false),
    GetOdfPath(wxT("Test.Organ_Hauptwerk_xml")));

  GOAssert(
    get(content, "Organ", "ChurchName") == "Test Organ",
    "ChurchName: " + get(content, "Organ", "ChurchName"));
  GOAssert(get(content, "Organ", "HasPedals") == "Y", "HasPedals");
  GOAssert(get(content, "Organ", "NumberOfManuals") == "1", "NumberOfManuals");
  GOAssert(get(content, "Organ", "NumberOfRanks") == "1", "NumberOfRanks");
  GOAssert(get(content, "Organ", "NumberOfPanels") == "0", "NumberOfPanels");
  GOAssert(get(content, "Panel000", "Name") == "Console", "Panel000 Name");

  // the manuals
  GOAssert(get(content, "Manual000", "Name") == "Pedal", "Manual000 Name");
  GOAssert(get(content, "Manual001", "Name") == "Great", "Manual001 Name");
  GOAssert(
    get(content, "Manual001", "FirstAccessibleKeyMIDINoteNumber") == "60",
    "Manual001 first key");
  GOAssert(
    get(content, "Manual001", "NumberOfAccessibleKeys") == "4",
    "Manual001 keys");

  // the stop and its rank
  GOAssert(
    get(content, "Manual001", "NumberOfStops") == "1"
      && get(content, "Manual001", "Stop001") == "101",
    "Manual001 should contain Stop101");
  GOAssert(get(content, "Stop101", "Name") == "Principal 8", "Stop101 Name");
  GOAssert(
    get(content, "Stop101", "NumberOfRanks") == "1"
      && get(content, "Stop101", "Rank001") == "001",
    "Stop101 should use Rank001");
  GOAssert(
    get(content, "Stop101", "NumberOfAccessiblePipes") == "4",
    "Stop101 NumberOfAccessiblePipes");
  GOAssert(
    get(content, "Rank001", "FirstMidiNoteNumber") == "60",
    "Rank001 FirstMidiNoteNumber");
  // the gap of the note 62 is filled
  GOAssert(
    get(content, "Rank001", "NumberOfLogicalPipes") == "4",
    "Rank001 NumberOfLogicalPipes: "
      + get(content, "Rank001", "NumberOfLogicalPipes"));
  GOAssert(
    get(content, "Rank001", "Pipe001")
      == "..\\OrganInstallationPackages\\000123\\Pipes\\Principal\\060.wav",
    "The sample path should have the actual case: "
      + get(content, "Rank001", "Pipe001"));
  GOAssert(get(content, "Rank001", "Pipe001Gain") == "-3", "Pipe001Gain");
  GOAssert(
    get(content, "Rank001", "Pipe001PitchTuning") == "<none>",
    "Pipe001 should not be retuned");
  GOAssert(
    get(content, "Rank001", "Pipe002") == get(content, "Rank001", "Pipe001"),
    "Pipe002 should borrow the sample of Pipe001");
  GOAssert(
    get(content, "Rank001", "Pipe002PitchTuning") == "100",
    "The borrowed sample should be retuned from its metadata: "
      + get(content, "Rank001", "Pipe002PitchTuning"));
  GOAssert(
    get(content, "Rank001", "Pipe003") == "DUMMY",
    "The missing note should be a dummy pipe");
  GOAssert(
    get(content, "Rank001", "Pipe004")
      == "..\\OrganInstallationPackages\\000123\\Pipes\\Principal\\063.wav",
    "Pipe004");
  GOAssert(
    get(content, "Rank001", "Pipe004PitchTuning") == "<none>",
    "Pipe004 has no pitch specification and should not be retuned");
  GOAssert(
    get(content, "Rank001", "Pipe001LoadRelease") == "N", "Pipe001LoadRelease");
  GOAssert(
    get(content, "Rank001", "Pipe001ReleaseCount") == "2",
    "Pipe001ReleaseCount");
  GOAssert(
    get(content, "Rank001", "Pipe001Release001MaxKeyPressTime") == "200",
    "Pipe001Release001MaxKeyPressTime");
  GOAssert(
    get(content, "Rank001", "Pipe001Release002MaxKeyPressTime") == "<none>",
    "The infinite release time should not be written");
  GOAssert(
    get(content, "Rank001", "Pipe001Release001ReleaseCrossfadeLength") == "45",
    "Pipe001Release001ReleaseCrossfadeLength");

  // the windchest group with the enclosure
  const std::string windchestId = get(content, "Rank001", "WindchestGroup");
  const std::string windchest = "WindchestGroup" + windchestId;
  const std::string enclosure
    = "Enclosure" + get(content, windchest.c_str(), "Enclosure001");

  GOAssert(
    get(content, windchest.c_str(), "NumberOfEnclosures") == "1",
    "The windchest group should have an enclosure");
  GOAssert(
    get(content, enclosure.c_str(), "Name") == "Swell box",
    "Enclosure name: " + get(content, enclosure.c_str(), "Name"));
  GOAssert(
    get(content, enclosure.c_str(), "MIDIInputNumber") == "1",
    "The real enclosure should get a MIDIInputNumber");

  // the coupler
  GOAssert(
    get(content, "Manual000", "NumberOfCouplers") == "1",
    "Manual000 should have a coupler");

  const std::string coupler
    = "Coupler" + get(content, "Manual000", "Coupler001");

  GOAssert(
    get(content, coupler.c_str(), "Name") == "Great to Pedal", "Coupler Name");
  GOAssert(
    get(content, coupler.c_str(), "DestinationManual") == "001",
    "Coupler DestinationManual");
  GOAssert(
    get(content, coupler.c_str(), "FirstMIDINoteNumber") == "36"
      && get(content, coupler.c_str(), "NumberOfKeys") == "61",
    "Coupler key range");
  GOAssert(
    get(content, coupler.c_str(), "Function") == "And"
      && get(content, coupler.c_str(), "SwitchCount") == "1",
    "The coupler should be controlled by a switch");

  // the switch linkage: the stop is controlled by its button OR the tutti
  const std::string stopSwitch
    = "Switch" + get(content, "Stop101", "Switch001");

  GOAssert(
    get(content, "Stop101", "Function") == "And",
    "The stop should be controlled by a switch");
  GOAssert(
    get(content, stopSwitch.c_str(), "Function") == "Or"
      && get(content, stopSwitch.c_str(), "SwitchCount") == "2",
    "The stop switch should be an OR gate of the tutti and of the drawstop");

  // the panel elements: 3 buttons and the swell shoe
  unsigned nSwitchButtons = 0;
  unsigned nEnclosureElements = 0;

  for (const auto &section : content)
    if (section.first.StartsWith(wxT("Panel000Element"))) {
      const std::string type
        = get(content, section.first.ToStdString().c_str(), "Type");

      nSwitchButtons += type == "Switch";
      nEnclosureElements += type == "Enclosure";
    }
  GOAssert(nSwitchButtons == 3, "There should be 3 switch buttons");
  GOAssert(nEnclosureElements == 1, "There should be 1 enclosure element");
  GOAssert(
    get(content, "Panel000Element003", "ImageOff")
      == "..\\OrganInstallationPackages\\000123\\Images\\stop_off.png",
    "The image path should have the actual case: "
      + get(content, "Panel000Element003", "ImageOff"));
}

void GOTestHauptwerkConverter::TestCompactFormatIsEquivalent() {
  const Fixture organ = make_test_organ("pipes\\principal\\060.WAV");
  const wxString odfPath = GetOdfPath(wxT("Test.Organ_Hauptwerk_xml"));
  const std::string compactXml = make_xml(organ, true);

  GOAssert(
    compactXml.find("<o><a>") != std::string::npos,
    "The fixture should be in the compact format");
  GOAssert(
    convert(make_xml(organ, false), odfPath) == convert(compactXml, odfPath),
    "The compact and the expanded formats should give the same organ");
}

void GOTestHauptwerkConverter::TestCompactFormatDefaults() {
  const std::string xml
    = make_xml(make_test_organ("pipes\\principal\\060.WAV"), true);
  GOHauptwerkOdf odf;

  // the defaults are omitted from the compact XML
  GOAssert(
    xml.find("<o><a>2e+0") == std::string::npos, "sanity of to_scientific");
  odf.Load(xml);

  GOHWObject *pKeyAction = odf.GetObjects("KeyAction").at(0);
  GOHWObject *pSwitch = odf.GetObject("Switch", 20);
  GOHWObject *pSample = odf.GetObject("Sample", 1);
  GOHWObject *pPipe = odf.GetObject("Pipe_SoundEngine01", 1);

  GOAssert(
    GOHWObject::getInt(pKeyAction, "MIDINoteNumOfFirstSourceKey", 0) == 36,
    "MIDINoteNumOfFirstSourceKey default");
  GOAssert(
    GOHWObject::getInt(pKeyAction, "NumberOfKeys", 0) == 61,
    "NumberOfKeys default");
  GOAssert(
    GOHWObject::getStr(pSwitch, "Clickable") == "Y",
    "The non default Clickable=Y should be kept");
  GOAssert(
    GOHWObject::getInt(pSample, "Pitch_SpecificationMethodCode", 0) == 1,
    "Pitch_SpecificationMethodCode default");
  GOAssert(
    GOHWObject::getStr(pPipe, "NormalMIDINoteNumber") == "6e+1",
    "The compact XML should contain the scientific notation");
  GOAssert(
    GOHWObject::getInt(pPipe, "NormalMIDINoteNumber", 0) == 60,
    "6e+1 should be read as 60");
}

void GOTestHauptwerkConverter::TestScientificNotation() {
  GOAssert(GOHWObject::parseInt("1.27e+2") == 127, "1.27e+2");
  GOAssert(GOHWObject::parseInt(" 42 ") == 42, "42 with spaces");
  GOAssert(GOHWObject::parseInt("-3") == -3, "-3");
  GOAssert(GOHWObject::parseInt("2.5e-1") == 0, "2.5e-1 rounds to 0");
  GOAssert(GOHWObject::parseInt("1.1999e+3") == 1200, "1.1999e+3");
  GOAssert(!GOHWObject::parseInt("Y"), "Y is not a number");
  GOAssert(!GOHWObject::parseInt(""), "an empty string is not a number");
  GOAssert(std::abs(*GOHWObject::parseFloat("2.5e-1") - 0.25) < 1e-9, "2.5e-1");
}

void GOTestHauptwerkConverter::TestEncryptedSampleSet() {
  const std::string error = get_error([this]() {
    convert(
      make_xml(make_test_organ("pipes\\principal\\060.hbw"), false),
      GetOdfPath(wxT("Test.Organ_Hauptwerk_xml")));
  });

  GOAssert(
    error.find("encrypted") != std::string::npos,
    "An encrypted sample set should be refused: " + error);
}

void GOTestHauptwerkConverter::TestInvalidFiles() {
  const wxString odfPath = GetOdfPath(wxT("Test.Organ_Hauptwerk_xml"));
  const std::string binaryError = get_error([&]() {
    convert(std::string("\x12\x34\x56 not an xml file", 20), odfPath);
  });
  const std::string customError = get_error([&]() {
    convert(
      make_xml(make_test_organ("060.wav"), false, "CustomOrgan"), odfPath);
  });
  const std::string noGeneralError = get_error([&]() {
    convert(
      "<?xml version=\"1.0\"?><Hauptwerk FileFormat=\"Organ\"></Hauptwerk>",
      odfPath);
  });

  GOAssert(
    binaryError.find("encrypted or is not a Hauptwerk") != std::string::npos,
    "A binary file should be refused: " + binaryError);
  GOAssert(
    customError.find("custom organ") != std::string::npos,
    "A custom organ file should be refused: " + customError);
  GOAssert(
    noGeneralError.find("_General") != std::string::npos,
    "A file without _General should be refused: " + noGeneralError);
}

void GOTestHauptwerkConverter::TestCompressedFile() {
  const std::string xml
    = make_xml(make_test_organ("pipes\\principal\\060.WAV"), false);
  const wxString plainPath = GetOdfPath(wxT("Plain.Organ_Hauptwerk_xml"));
  const wxString gzPath = GetOdfPath(wxT("Gz.Organ_Hauptwerk_xml"));
  GOBuffer<uint8_t> buffer;
  std::string plainXml;
  std::string gzXml;
  wxString plainHash;
  wxString gzHash;

  buffer.Append((const uint8_t *)xml.data(), xml.size());
  GOAssert(compressBuffer(buffer), "compressBuffer");
  write_text_file(plainPath, xml);
  write_file(gzPath, buffer.get(), buffer.GetSize());
  GOHauptwerkConverter::readOdfFile(plainPath, plainXml, plainHash);
  GOHauptwerkConverter::readOdfFile(gzPath, gzXml, gzHash);
  GOAssert(plainXml == xml, "The plain file should be read unchanged");
  GOAssert(gzXml == xml, "The gzipped file should be decompressed");
  GOAssert(
    !plainHash.IsEmpty() && plainHash != gzHash,
    "The hash should be computed on the raw file bytes");
  std::filesystem::remove(plainPath.ToStdString());
  std::filesystem::remove(gzPath.ToStdString());
}

void GOTestHauptwerkConverter::TestLoadInGrandOrgue() {
  const wxString odfPath = GetOdfPath(wxT("Test.Organ_Hauptwerk_xml"));
  const wxString workDir = m_dir + wxT("/work");
  GOTestHauptwerkLoading::Result result;

  write_text_file(
    odfPath, make_xml(make_test_organ("pipes\\principal\\060.WAV"), true));
  wxFileName::Mkdir(workDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  GOTestHauptwerkLoading::loadOrgan(odfPath, workDir, 0, result);
  GOAssert(
    result.loadError.IsEmpty(),
    "The converted organ should load: "
      + result.loadError.ToStdString(wxConvUTF8));

  std::string problems;

  for (const std::string &error : result.errors)
    problems += "\n  " + error;
  for (const std::string &error : result.objectErrors)
    problems += "\n  " + error;
  GOAssert(problems.empty(), "Loading problems:" + problems);
  GOAssert(result.nManuals == 2, "manuals: " + result.ToString());
  GOAssert(result.nStops == 1, "stops: " + result.ToString());
  GOAssert(result.nCouplers == 1, "couplers: " + result.ToString());
  GOAssert(result.nRanks == 1, "ranks: " + result.ToString());
  GOAssert(result.nPipes == 4, "pipes: " + result.ToString());
  GOAssert(result.nEnclosures == 1, "enclosures: " + result.ToString());
}
