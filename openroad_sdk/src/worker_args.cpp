#include "openvlsi_openroad/worker_args.hpp"

#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <sstream>

namespace openvlsi::openroad {
namespace {

std::filesystem::path resolve(const std::filesystem::path &runDir, const std::filesystem::path &value) {
    if (value.empty())
        return {};
    std::filesystem::path path(value);
    if (path.is_relative())
        path = runDir / path;
    return path.lexically_normal();
}

std::vector<std::string> splitCommaList(const std::string &value) {
    std::vector<std::string> result;
    std::stringstream stream(value);
    std::string item;
    while (std::getline(stream, item, ',')) {
        const auto first = item.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
            continue;
        const auto last = item.find_last_not_of(" \t\r\n");
        result.push_back(item.substr(first, last - first + 1));
    }
    return result;
}

bool parseNumber(const std::string &text, double &value) {
    if (text.empty())
        return false;
    errno = 0;
    char *end = nullptr;
    const double parsed = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || errno == ERANGE || !std::isfinite(parsed))
        return false;
    value = parsed;
    return true;
}

bool parseInteger(const std::string &text, int &value) {
    if (text.empty())
        return false;
    errno = 0;
    char *end = nullptr;
    const long parsed = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0' || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX)
        return false;
    value = static_cast<int>(parsed);
    return true;
}

StageArgsParseResult failure(std::string message) {
    StageArgsParseResult result;
    result.ok = false;
    result.exitCode = kWorkerUsageExitCode;
    result.error = std::move(message);
    return result;
}

template <typename Next> std::string parseNumberOption(const std::string &option, Next &&next, double &target) {
    const auto *text = next();
    if (!text)
        return "Missing value for " + option;
    if (!parseNumber(*text, target))
        return "Invalid number for " + option + ": " + *text;
    return {};
}

bool validMacroOrientationNormalized(const std::string &orientation) {
    std::string normalized;
    normalized.reserve(orientation.size());
    for (const char character : orientation) {
        if (character == ' ' || character == '\t')
            continue;
        if (character >= 'A' && character <= 'Z')
            normalized.push_back(static_cast<char>(character - 'A' + 'a'));
        else
            normalized.push_back(character);
    }
    return normalized == "r0" || normalized == "r90" || normalized == "r180" || normalized == "r270" ||
           normalized == "mx" || normalized == "my" || normalized == "mx90" || normalized == "my90";
}

} // namespace

bool parseWorkerStage(const std::string &text, Stage &stage) {
    if (text == "floorplan")
        stage = Stage::floorplan;
    else if (text == "placement")
        stage = Stage::placement;
    else if (text == "cts")
        stage = Stage::cts;
    else if (text == "routing")
        stage = Stage::routing;
    else if (text == "final")
        stage = Stage::final;
    else
        return false;
    return true;
}

bool validPinSide(const std::string &side) {
    return side == "left" || side == "right" || side == "top" || side == "bottom";
}

bool validMacroOrientation(const std::string &orientation) { return validMacroOrientationNormalized(orientation); }

StageArgsParseResult parseStageArgs(const std::vector<std::string> &args) {
    if (args.empty())
        return failure("Missing stage name");
    StageArgsParseResult result;
    auto &job = result.job;
    if (!parseWorkerStage(args.front(), job.stage))
        return failure("Unknown stage: " + args.front());

    for (std::size_t index = 1; index < args.size(); ++index) {
        const std::string option = args[index];
        // Returns the option's value and advances the loop cursor, or nullptr
        // when the value is missing at the end of the argument list.
        const auto nextValue = [&]() -> const std::string * {
            if (index + 1 >= args.size())
                return nullptr;
            return &args[++index];
        };
        // Reads one string value into `target`; returns an empty string on
        // success or the diagnostic to report.
        const auto nextString = [&](std::string &target) -> std::string {
            const auto *value = nextValue();
            if (!value)
                return "Missing value for " + option;
            target = *value;
            return {};
        };

        if (option == "--run-dir") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.run_dir = value;
        } else if (option == "--top") {
            if (const auto error = nextString(job.top); !error.empty())
                return failure(error);
        } else if (option == "--pdk") {
            if (const auto error = nextString(job.pdk); !error.empty())
                return failure(error);
        } else if (option == "--stack") {
            if (const auto error = nextString(job.stack); !error.empty())
                return failure(error);
        } else if (option == "--corner") {
            if (const auto error = nextString(job.corner); !error.empty())
                return failure(error);
        } else if (option == "--tech-lef") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.tech_lef.emplace_back(value);
        } else if (option == "--cell-lef") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.cell_lef.emplace_back(value);
        } else if (option == "--liberty") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.liberty.emplace_back(value);
        } else if (option == "--verilog") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.verilog = value;
        } else if (option == "--sdc") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.sdc = value;
        } else if (option == "--input-db") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.input_db = value;
        } else if (option == "--output-db") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.output_db = value;
        } else if (option == "--output-def") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.output_def = value;
        } else if (option == "--output-verilog") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.output_verilog = value;
        } else if (option == "--output-sdc") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.output_sdc = value;
        } else if (option == "--output-spef") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.output_spef = value;
        } else if (option == "--output-drc") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.output_drc = value;
        } else if (option == "--metrics") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.metrics_file = value;
        } else if (option == "--log") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.log_file = value;
        } else if (option == "--tapcell-script") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.tapcell_script = value;
        } else if (option == "--pdn-script") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.pdn_script = value;
        } else if (option == "--utilization") {
            if (const auto error = parseNumberOption(option, nextValue, job.options.utilization); !error.empty())
                return failure(error);
        } else if (option == "--aspect-ratio") {
            if (const auto error = parseNumberOption(option, nextValue, job.options.aspect_ratio); !error.empty())
                return failure(error);
        } else if (option == "--core-space") {
            if (const auto error = parseNumberOption(option, nextValue, job.options.core_space); !error.empty())
                return failure(error);
        } else if (option == "--die-area" || option == "--core-area") {
            double coordinates[4] = {};
            for (double &coordinate : coordinates) {
                const auto error = parseNumberOption(option, nextValue, coordinate);
                if (!error.empty())
                    return failure(error);
            }
            const Rect rect{coordinates[0], coordinates[1], coordinates[2] - coordinates[0],
                            coordinates[3] - coordinates[1]};
            if (option == "--die-area")
                job.options.die_area = rect;
            else
                job.options.core_area = rect;
        } else if (option == "--site") {
            if (const auto error = nextString(job.options.site); !error.empty())
                return failure(error);
        } else if (option == "--io-horizontal") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.options.io_horizontal_layers = splitCommaList(value);
        } else if (option == "--io-vertical") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.options.io_vertical_layers = splitCommaList(value);
        } else if (option == "--pin-placement") {
            const auto *side = nextValue();
            if (!side)
                return failure("Missing value for " + option);
            const auto *pin = nextValue();
            if (!pin)
                return failure("Missing value for " + option);
            if (!validPinSide(*side))
                return failure("Invalid pin side: " + *side);
            job.options.pins.push_back({*pin, *side});
        } else if (option == "--macro-placement") {
            const auto *cell = nextValue();
            if (!cell)
                return failure("Missing value for " + option);
            const auto *x = nextValue();
            if (!x)
                return failure("Missing value for " + option);
            const auto *y = nextValue();
            if (!y)
                return failure("Missing value for " + option);
            const auto *orientation = nextValue();
            if (!orientation)
                return failure("Missing value for " + option);
            if (cell->empty())
                return failure("Empty macro cell name for " + option);
            MacroPlacement placement;
            placement.cell = *cell;
            if (!parseNumber(*x, placement.x))
                return failure("Invalid number for " + option + ": " + *x);
            if (!parseNumber(*y, placement.y))
                return failure("Invalid number for " + option + ": " + *y);
            if (!validMacroOrientation(*orientation))
                return failure("Invalid macro orientation: " + *orientation);
            placement.orientation = *orientation;
            job.options.macros.push_back(std::move(placement));
        } else if (option == "--placement-density") {
            if (const auto error = parseNumberOption(option, nextValue, job.options.placement_density);
                !error.empty())
                return failure(error);
        } else if (option == "--timing-driven") {
            job.options.timing_driven = true;
        } else if (option == "--routability-driven") {
            job.options.routability_driven = true;
        } else if (option == "--cts-root-buffer") {
            if (const auto error = nextString(job.options.cts_root_buffer); !error.empty())
                return failure(error);
        } else if (option == "--cts-buffers") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.options.cts_buffers = splitCommaList(value);
        } else if (option == "--routing-min-layer") {
            if (const auto error = nextString(job.options.routing_min_layer); !error.empty())
                return failure(error);
        } else if (option == "--routing-max-layer") {
            if (const auto error = nextString(job.options.routing_max_layer); !error.empty())
                return failure(error);
        } else if (option == "--no-antenna-repair") {
            job.options.antenna_repair = false;
        } else if (option == "--fill-cell") {
            std::string value;
            if (const auto error = nextString(value); !error.empty())
                return failure(error);
            job.options.fill_cells.push_back(value);
        } else if (option == "--extraction-model") {
            if (const auto error = nextString(job.options.extraction_model); !error.empty())
                return failure(error);
        } else if (option == "--threads") {
            const auto *value = nextValue();
            if (!value)
                return failure("Missing value for " + option);
            if (!parseInteger(*value, job.threads))
                return failure("Invalid number for " + option + ": " + *value);
        } else {
            return failure("Unknown option: " + option);
        }
    }

    if (job.run_dir.empty())
        return failure("--run-dir is required");
    std::error_code status;
    const auto absoluteRunDir = std::filesystem::absolute(job.run_dir, status);
    if (status)
        return failure("Invalid --run-dir: " + job.run_dir.string());
    job.run_dir = absoluteRunDir.lexically_normal();
    job.verilog = resolve(job.run_dir, job.verilog);
    job.sdc = resolve(job.run_dir, job.sdc);
    job.input_db = resolve(job.run_dir, job.input_db);
    job.output_db = resolve(job.run_dir, job.output_db);
    job.output_def = resolve(job.run_dir, job.output_def);
    job.output_verilog = resolve(job.run_dir, job.output_verilog);
    job.output_sdc = resolve(job.run_dir, job.output_sdc);
    job.output_spef = resolve(job.run_dir, job.output_spef);
    job.output_drc = resolve(job.run_dir, job.output_drc);
    job.metrics_file = resolve(job.run_dir, job.metrics_file);
    job.log_file = resolve(job.run_dir, job.log_file);
    job.tapcell_script = resolve(job.run_dir, job.tapcell_script);
    job.pdn_script = resolve(job.run_dir, job.pdn_script);
    for (auto &lef : job.tech_lef)
        lef = resolve(job.run_dir, lef);
    for (auto &lef : job.cell_lef)
        lef = resolve(job.run_dir, lef);
    for (auto &liberty : job.liberty)
        liberty = resolve(job.run_dir, liberty);

    result.ok = true;
    result.exitCode = 0;
    result.error.clear();
    return result;
}

} // namespace openvlsi::openroad
