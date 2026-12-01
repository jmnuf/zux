#define NOB_IMPLEMENTATION
#include "nob.h"

#define BUILD_FOLDER "./build/"

Cmd cmd = {0};

void usage(const char *program_name) {
  printf("Usage: %s [FLAGS] [run [..RUN_ARGS]]\n", program_name);
  printf("    run        ---        Run built executable\n");
  printf("Flags:\n");
  printf("    -B         ---        Force re-building\n");
  printf("    -g         ---        Include debug information\n");
}

void cc_debug_info(Cmd *cmd) {
#if defined(_MSC_VER) && !defined(__clang__)
  cmd_append(cmd, "/DEBUG");
#else
  cmd_append(cmd, "-ggdb");
#endif
}

void etags(Cmd *cmd) {
  cmd_append(cmd, "etags", "-o", "TAGS");
  cmd_append(cmd, "./src/lexer.c");
  cmd_append(cmd, "./src/parsing.c");
  cmd_append(cmd, "./src/ints.h");
  cmd_append(cmd, "./src/vm.c");
  cmd_append(cmd, "./src/main.c");
  cmd_append(cmd, "./src/ciao.h");
  cmd_append(cmd, "./thirdparty/ciao_ca.h");
  cmd_append(cmd, "./thirdparty/ciao_strut.h");
  cmd_append(cmd, "./thirdparty/ciao_vista.h");
  cmd_append(cmd, "./nob.c");
  cmd_append(cmd, "./nob.h");
  if (needs_rebuild("TAGS", cmd->items + 3, cmd->count-3)) {
    cmd_run(cmd);
  } else {
    cmd->count = 0;
  }
}

int main(int argc, char **argv) {
  NOB_GO_REBUILD_URSELF(argc, argv);

  bool should_run = false;
  bool force_rebuild = false;
  bool with_debug_info = false;
  while (argc > 0) {
    const char *arg = shift(argv, argc);

    if (strcmp(arg, "-B") == 0) {
      force_rebuild = true;
      continue;
    }

    if (strcmp(arg, "-g") == 0) {
      with_debug_info = true;
      continue;
    }

    if (strcmp(arg, "-etags") == 0) {
      etags(&cmd);
      continue;
    }

    if (strcmp(arg, "run") == 0) {
      should_run = true;
      break;
    }
  }

  if (!mkdir_if_not_exists(BUILD_FOLDER)) return 1;

  const char *output_path = BUILD_FOLDER"zux";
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
  };
  size_t input_paths_count = ARRAY_LEN(input_paths);
  if (force_rebuild || needs_rebuild(output_path, input_paths, input_paths_count)) {
    nob_cc(&cmd);
    nob_cc_flags(&cmd);
    nob_cc_output(&cmd, BUILD_FOLDER"zux");

    nob_cc_inputs(&cmd, "src/main.c");
    nob_cc_inputs(&cmd, "-I.");
    nob_cc_inputs(&cmd, "-I./thirdparty");

    if (with_debug_info) cc_debug_info(&cmd);

    if (!cmd_run(&cmd)) return 1;
  }
  nob_log(INFO, "Unit %s is up to date", output_path);

  if (should_run) {
    cmd_append(&cmd, output_path);
    for (size_t i = 0; i < argc; ++i) {
      cmd_append(&cmd, argv[i]);
    }

    // if (!cmd_run(&cmd)) return 1;
    cmd_run(&cmd);
  }

  return 0;
}

