#define NOB_IMPLEMENTATION
#include "nob.h"

#define BUILD_FOLDER "./build/"

Cmd cmd = {0};

bool nobc__walk_delete_func(Nob_Walk_Entry entry);
bool nobc_delete_folder(const char *file_path);

bool nobc__walk_delete_func(Nob_Walk_Entry entry) {
  return nob_delete_file(entry.path);
}
bool nobc_delete_folder(const char *folder_path) {
  Nob_Log_Level l = minimal_log_level;
  minimal_log_level = WARNING;
  if (!nob_file_exists(folder_path)) goto fail;
  if (!nob_walk_dir(folder_path, nobc__walk_delete_func, .post_order = true)) goto fail;
  minimal_log_level = l;
  nob_log(INFO, "Deleted folder: %s", folder_path);
  return true;
fail:
  minimal_log_level = l;
  return false;
}

void usage(const char *program_name) {
  printf("Usage: %s [FLAGS] [run [..RUN_ARGS]]\n", program_name);
  printf("    run        ---        Run built executable\n");
  printf("Flags:\n");
  printf("    -B         ---        Force re-building\n");
  printf("    -g         ---        Include debug information\n");
  printf("    -C         ---        Delete build folder before building\n");
  printf("    -T         ---        Generate etags TAGS file\n");
}

void cc_debug_info(Cmd *cmd) {
  cmd_append(cmd, "-ggdb");
  cmd_append(cmd, "-fsanitize=address,undefined");
}

const char *input_paths[] = {
  "./src/main.c",
  "./src/lexer.c",
  "./src/parsing.c",
  "./src/ints.h",
  "./src/vm.c",
  "./src/ciao.h",
  "./thirdparty/ciao_ca.h",
  "./thirdparty/ciao_strut.h",
  "./thirdparty/ciao_vista.h",
  "./thirdparty/dieq.h",
  "./thirdparty/fantom-fview.h",
};
size_t input_paths_count = ARRAY_LEN(input_paths);

void etags(Cmd *cmd) {
  cmd_append(cmd, "etags", "-o", "TAGS");
  for (size_t i = 0; i < input_paths_count; ++i) {
    cmd_append(cmd, input_paths[i]);
  }
  cmd_append(cmd, "./nob.c", "./nob.h");
  if (needs_rebuild("TAGS", cmd->items + 3, cmd->count-3)) {
    cmd_run(cmd);
  } else {
    cmd->count = 0;
  }
}

int main(int argc, char **argv) {
  NOB_GO_REBUILD_URSELF(argc, argv);

  bool should_run = false;
  bool clean_build = false;
  bool force_rebuild = false;
  bool with_debug_info = false;
  bool generate_tags = false;
  bool with_optimizations = false;
  while (argc > 0) {
    const char *arg = shift(argv, argc);

    if (strcmp(arg, "-etags") == 0) {
      generate_tags = true;
      continue;
    }

    if (strcmp(arg, "run") == 0) {
      should_run = true;
      break;
    }

    if (*arg == '-') { // I legit am writing the letters in upper case or lower case by whim not logic
      size_t len = strlen(arg);
      if (len == 1) continue;
      shift(arg, len);
      while (len) {
        char f = shift(arg, len);
        switch(f) {
        case 'b':
          force_rebuild = true;
          break;
        case 'g':
          with_debug_info = true;
          break;
        case 'T':
          generate_tags = true;
          break;
        case 'C':
          clean_build = true;
          break;
        case 'O':
          with_optimizations = true;
          break;
        default:
          nob_log(WARNING, "Unknown flag ignored: %c", f);
        }
      }
      continue;
    }
  }

  if (generate_tags) etags(&cmd);

  if (clean_build) nobc_delete_folder(BUILD_FOLDER);
  if (!mkdir_if_not_exists(BUILD_FOLDER)) return 1;

  const char *output_path = BUILD_FOLDER"zx";
  if (with_debug_info) output_path = temp_sprintf("%s-dbg", output_path);
  if (with_optimizations) output_path = temp_sprintf("%s-optimized", output_path);
  if (!with_debug_info && !with_optimizations) output_path = temp_sprintf("%s-dev", output_path);
  if (force_rebuild || needs_rebuild(output_path, input_paths, input_paths_count)) {
    cmd_append(&cmd, "cc");
    cmd_append(&cmd, "-Wall", "-Wextra");
    cmd_append(&cmd, "-o", output_path);

    cmd_append(&cmd, "src/main.c");
    cmd_append(&cmd, "-I.");

    if (with_debug_info) cc_debug_info(&cmd);
    if (with_optimizations) cmd_append(&cmd, "-O3");

    if (!cmd_run(&cmd)) return 1;
  }
  nob_log(INFO, "Unit %s is up to date", output_path);

  if (should_run) {
    cmd_append(&cmd, output_path);
    for (size_t i = 0; i < argc; ++i) {
      cmd_append(&cmd, argv[i]);
    }

    cmd_run(&cmd);
  }

  return 0;
}

