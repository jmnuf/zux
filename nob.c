
#if defined(_MSC_VER) && !defined(__clang__)
#    define NOB_REBUILD_URSELF(binary_path, source_path) "cl.exe", nob_temp_sprintf("/Fe:%s", (binary_path)), source_path, "/utf-8", "/nologo", "/D_CRT_SECURE_NO_WARNINGS"
#    define _CL_EXE
#endif


#define NOB_IMPLEMENTATION
#include "nob.h"

#define BUILD_FOLDER "./build/"
#ifdef _CL_EXE
#  define LEXER_OBJ_PATH  BUILD_FOLDER"lexer.obj"
#  define PARSER_OBJ_PATH BUILD_FOLDER"parser.obj"
#else
#  define LEXER_OBJ_PATH  BUILD_FOLDER"lexer.o"
#  define PARSER_OBJ_PATH BUILD_FOLDER"parser.o"
#endif


typedef struct {
  bool clean_build;
  bool rebuild;
  bool debug;
  bool etags;
  bool optimize;
} Flags;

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

void print_usage(const char *program_name) {
  printf("Usage: %s [FLAGS] [run <program> [..RUN_ARGS]]\n", program_name);
  printf("    run        ---        Run one of the built executables, zuxc to compile and zuxm to run compiled bytecode\n");
  printf("Flags:\n");
  printf("    -B         ---        Force re-building\n");
  printf("    -g         ---        Include debug information\n");
  printf("    -C         ---        Delete build folder before building\n");
  printf("    -T         ---        Generate etags TAGS file\n");
}

void cc(Cmd *cmd) {
#ifdef _CL_EXE
  cmd_append(cmd, "cl.exe");
#else
  cmd_append(cmd, "cc");
#endif
}

void cc_debug_info(Cmd *cmd) {
#ifdef _CL_EXE
  cmd_append(cmd, "/Zi");
#else
  cmd_append(cmd, "-ggdb");
  cmd_append(cmd, "-fsanitize=address,undefined");
#endif
}

void cc_optimize(Cmd *cmd) {
#ifdef _CL_EXE
  cmd_append(cmd, "/O2");
#else
  cmd_append(cmd, "-O3");
#endif
}

void cc_flags(Cmd *cmd) {
#ifdef _CL_EXE
  cmd_append(cmd, "/W4", "/nologo", "/D_CRT_SECURE_NO_WARNINGS");
  cmd_append(cmd, "/utf-8", "/diagnostics:caret");
  // Some of these warnings are from nob.h the other is from particular coding style
  // Disable warnings: C4200+4201(size 0 struct/union), C4267+C4244(possible loss of data int conversion)
  //         C4709(comma expression in index field), C4702(Unreachable code)
  cmd_append(cmd, "/wd4200", "/wd4201", "/wd4267", "/wd4244", "/wd4709", "/wd4702");
#else
  cmd_append(cmd, "-Wall", "-Wextra");
  cmd_append(cmd, "-pedantic");
  cmd_append(cmd, "-Werror=switch-enum", "-Werror=switch");
  cmd_append(cmd, "-Werror=format");
#endif
}

void cc_include_path(Cmd *cmd, const char *include_path) {
#ifdef _CL_EXE
  cmd_append(cmd, "/I", include_path);
#else
  cmd_append(cmd, "-I", include_path);
#endif
}

#define cc_inputs(cmd, ...) cmd_append((cmd), __VA_ARGS__)

void cc_compile_only(Cmd *cmd) {
#ifdef _CL_EXE
  cmd_append(cmd, "/c");
#else
  cmd_append(cmd, "-c");
#endif
}

void cc_output_o(Cmd *cmd, const char *output_path) {
#ifdef _CL_EXE
  cmd_append(cmd, "/Fo:", output_path);
#else
  cmd_append(cmd, "-o", output_path);
#endif
}

void cc_output_exe(Cmd *cmd, const char *output_path) {
#ifdef _CL_EXE
  cmd_append(cmd, temp_sprintf("/Fe:%s.exe", output_path));
#else
  cmd_append(cmd, "-o", output_path);
#endif
}

const char *input_paths[] = {
  "./src/zuxc.c",
  "./src/zuxm.c",
  "./src/lexer.c",
  "./src/lexer.h",
  "./src/parsing.c",
  "./src/parsing.h",
  "./src/ints.h",
  "./src/vm.c",
  "./src/vm-types.h",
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

const char *generate_output_path(const char *base_name, Flags flags) {
  const char *output_path = temp_sprintf(BUILD_FOLDER"%s", base_name);
  if (flags.debug) output_path = temp_sprintf("%s-dbg", output_path);
  if (flags.optimize) output_path = temp_sprintf("%s-optimized", output_path);
  if (!flags.debug && !flags.optimize) output_path = temp_sprintf("%s-dev", output_path);
  return output_path;
}

bool build_lexer_obj(Cmd *cmd, Procs *procs, Flags flags) {
  const char *output_path = LEXER_OBJ_PATH;
  const char *input_paths[] = {
    "./src/lexer.c",
    "./src/lexer.h",
    "./src/ints.h",
    "./thirdparty/ciao_strut.h",
    "./thirdparty/ciao_vista.h",
  };
  size_t input_paths_count = ARRAY_LEN(input_paths);
  if (flags.rebuild || needs_rebuild(output_path, input_paths, input_paths_count)) {
    cc(cmd);
    cc_flags(cmd);
    cc_compile_only(cmd);
    cc_output_o(cmd, output_path);
    cc_inputs(cmd, "./src/lexer.c");
    cc_include_path(cmd, ".");
    cc_optimize(cmd);
    if (!cmd_run(cmd, .async = procs)) return false;
  }
  nob_log(INFO, "Unit %s is up to date", output_path);
  return true;
}

bool build_parser_obj(Cmd *cmd, Procs *procs, Flags flags) {
  const char *output_path = PARSER_OBJ_PATH;
  const char *input_paths[] = {
    "./src/parsing.c",
    "./src/ints.h",
    "./src/lexer.h",
    "./src/vm-types.h",
    "./nob.h",
    "./thirdparty/fantom-fview.h",
    "./src/ciao.h",
    "./thirdparty/ciao_ca.h",
    "./thirdparty/ciao_strut.h",
    "./thirdparty/ciao_vista.h",
  };
  size_t input_paths_count = ARRAY_LEN(input_paths);
  if (flags.rebuild || needs_rebuild(output_path, input_paths, input_paths_count)) {
    cc(cmd);
    cc_flags(cmd);
    cc_compile_only(cmd);
    cc_output_o(cmd, output_path);
    cc_inputs(cmd, "./src/parsing.c");
    cc_include_path(cmd, ".");
    cc_optimize(cmd);
    if (!cmd_run(cmd, .async = procs)) return false;
  }
  nob_log(INFO, "Unit %s is up to date", output_path);
  return true;
}

bool build_zuxc(Cmd *cmd, Procs *procs, Flags flags) {
  const char *output_path = generate_output_path("zuxc", flags);
  const char *input_paths[] = {
    "./src/zuxc.c",
    "./src/vm.c",
    "./src/vm-types.h",
    "./src/lexer.h",
    "./src/parsing.h",
    LEXER_OBJ_PATH,
    PARSER_OBJ_PATH,
    "./nob.h",
    "./src/ciao.h",
    "./thirdparty/fantom-fview.h",
    "./thirdparty/ciao_ca.h",
    "./thirdparty/ciao_strut.h",
    "./thirdparty/ciao_vista.h",
  };
  size_t input_paths_count = ARRAY_LEN(input_paths);
  if (flags.rebuild || needs_rebuild(output_path, input_paths, input_paths_count)) {
    cc(cmd);
    cc_flags(cmd);
    cc_output_exe(cmd, output_path);
#ifdef _CL_EXE
    cc_output_o(cmd, BUILD_FOLDER);
#endif

    cc_inputs(cmd, "./src/zuxc.c");
    cc_inputs(cmd, LEXER_OBJ_PATH, PARSER_OBJ_PATH);

    cc_include_path(cmd, ".");

    if (flags.debug) cc_debug_info(cmd);
    if (flags.optimize) cc_optimize(cmd);

    if (!cmd_run(cmd)) return false;
  }
  nob_log(INFO, "Unit %s is up to date", output_path);
  
  return true;
}

bool build_zuxm(Cmd *cmd, Procs *procs, Flags flags) {
  const char *output_path = generate_output_path("zuxm", flags);
  const char *input_paths[] = {
    "./src/zuxm.c",
    "./src/vm.c",
    "./src/vm-types.h",
    "./nob.h",
    "./thirdparty/fantom-fview.h",
    "./thirdparty/dieq.h",
    "./thirdparty/ciao_ca.h",
    "./thirdparty/ciao_strut.h",
    "./thirdparty/ciao_vista.h",
  };
  size_t input_paths_count = ARRAY_LEN(input_paths);
  if (flags.rebuild || needs_rebuild(output_path, input_paths, input_paths_count)) {
    cc(cmd);
    cc_flags(cmd);
    cc_output_exe(cmd, output_path);
#ifdef _CL_EXE
    cc_output_o(cmd, BUILD_FOLDER);
#endif

    cc_inputs(cmd, "./src/zuxm.c");
    cc_include_path(cmd, ".");

    if (flags.debug) cc_debug_info(cmd);
    if (flags.optimize) cc_optimize(cmd);

    if (!cmd_run(cmd, .async = procs)) return false;
  }
  nob_log(INFO, "Unit %s is up to date", output_path);
  
  return true;
}

int main(int argc, char **argv) {
  NOB_GO_REBUILD_URSELF(argc, argv);

  const char *program_name = shift(argv, argc);
  bool should_run = false;
  Flags flags = {0};
  Procs _procs = {0};
  Procs *procs = NULL;
  const char *run_program = NULL;
  while (argc > 0) {
    const char *arg = shift(argv, argc);

    if (strcmp(arg, "run") == 0) {
      should_run = true;
      if (argc == 0) {
        nob_log(ERROR, "No program provided. Programs are zuxc and zuxm");
        print_usage(program_name);
        return 1;
      }
      run_program = shift(argv, argc);
      if (strcmp(run_program, "zuxc") != 0 && strcmp(run_program, "zuxm") != 0 && strcmp(run_program, "examples") != 0) {
        nob_log(ERROR, "Invalid program provided. Programs are zuxc, zuxm, and examples");
        return 1;
      }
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
          flags.rebuild = true;
          break;
        case 'g':
          flags.debug = true;
          break;
        case 'T':
          flags.etags = true;
          break;
        case 'C':
          flags.clean_build = true;
          break;
        case 'O':
          flags.optimize = true;
          break;
        case 'a':
          procs = &_procs;
          break;
        default:
          nob_log(WARNING, "Unknown flag ignored: %c", f);
        }
      }
      continue;
    }
  }

  if (flags.etags) etags(&cmd);

  if (flags.clean_build) nobc_delete_folder(BUILD_FOLDER);
  if (!mkdir_if_not_exists(BUILD_FOLDER)) return 1;

  if (!build_lexer_obj(&cmd, procs, flags)) return 1;
  if (!build_parser_obj(&cmd, procs, flags)) return 1;
  if (procs && !procs_wait_and_reset(procs)) return 1;

  if (!build_zuxc(&cmd, procs, flags)) return 1;
  if (!build_zuxm(&cmd, procs, flags)) return 1;
  if (procs && !procs_wait_and_reset(procs)) return 1;
  if (mkdir_if_not_exists(BUILD_FOLDER".zux-libs")) {
    if (!copy_directory_recursively("std", BUILD_FOLDER".zux-libs/std")) {
      nob_log(WARNING, "Failed to copy libs onto standard library path");
    }
  } else {
    nob_log(WARNING, "Failed to create folder for standard library");
  }

  if (should_run) {
    if (strcmp(run_program, "examples") == 0) {
      procs = &_procs;
      File_Paths examples = {0};
      if (!read_entire_dir("./examples/", &examples)) return 1;
      size_t save_point = temp_save();
      const char *zux_path = generate_output_path("zuxc", flags);
      da_foreach(const char*, it, &examples) {
        String_View v = sv_from_cstr(*it);
        if (!sv_ends_with_cstr(v, ".zux")) continue;
        const char *file_name = temp_sprintf("%.*s", (int)(strrchr(v.data, '.') - v.data), v.data);
        cmd_append(&cmd, zux_path);
        cmd_append(&cmd, temp_sprintf("./examples/%s.zux", file_name), temp_sprintf(BUILD_FOLDER"%s.bzx", file_name));
        if (!cmd_run(&cmd, .async = procs)) return 1;
      }
      if (!procs_wait_and_reset(procs)) return 1;
      temp_rewind(save_point);
      zux_path = generate_output_path("zuxm", flags);
      da_foreach(const char*, it, &examples) {
        String_View v = sv_from_cstr(*it);
        if (!sv_ends_with_cstr(v, ".zux")) continue;
        const char *file_name = temp_sprintf("%.*s", (int)(strrchr(v.data, '.') - v.data), v.data);
        cmd_append(&cmd, zux_path);
        cmd_append(&cmd, temp_sprintf(BUILD_FOLDER"%s.bzx", file_name));
        if (strcmp(file_name, "print-args") == 0) {
          cmd_append(&cmd, "foo", "bar", "baz");
        } else if (strcmp(file_name, "pfile") == 0) {
          cmd_append(&cmd, "README.md");
        }
        if (!cmd_run(&cmd)) return 1;
      }
      nob_delete_file("foo.txt");
    } else {
      const char *output_path = generate_output_path(run_program, flags);
      cmd_append(&cmd, output_path);
      for (size_t i = 0; i < argc; ++i) {
        cmd_append(&cmd, argv[i]);
      }
      cmd_run(&cmd);
    }
  }

  return 0;
}

