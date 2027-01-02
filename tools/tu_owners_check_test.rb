#!/usr/bin/env ruby
# frozen_string_literal: true

require "tmpdir"
require "open3"
require_relative "tu_owners_check"

def rejects(pattern)
  yield
rescue RuntimeError => e
  raise unless pattern.match?(e.message)
else
  abort "expected failure matching #{pattern.inspect}"
end

rows = <<~TSV
  source\trole\tbuild
  src/main.c\tdriver\tcore
  src/codegen.c\temit\tcore
  src/inline_rbs.c\tparse\tparser
  src/rbs_map.c\tparse\trbs
  src/re_lit_check.c\tmodel\tregexp
  src/emit_trace.c\treport\ttrace
TSV
units = TuOwners.parse(rows)
rejects(/duplicate/) { TuOwners.parse(rows + "src/main.c\tbase\tcore\n") }
rejects(/unknown role/) { TuOwners.parse(rows.sub("driver", "anything")) }
rejects(/unknown build/) { TuOwners.parse(rows.sub("core", "extra")) }
rejects(/malformed/) { TuOwners.parse(rows.sub("src/main", "src/../main")) }
Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    Dir.mkdir("tools")
    Dir.mkdir("src")
    File.write(TuOwners::PATH, rows)
    rejects(/stale/) { TuOwners.read }
    units.each_key { |name| File.write(name, "") }
    Dir.mkdir("src/other")
    File.write("src/other/extra.c", "")
    rejects(%r{unowned.*other/extra}) { TuOwners.read }
  end
end

core = %w[build/csrc/main.o build/csrc/codegen.o]
parser = %w[build/csrc/inline_rbs.o]
compiler = core + parser + %w[build/csrc/re_lit_check.o]
support = %w[build/regexp/re_compile.o]
groups = {
  "core" => core, "parser" => parser, "no-rbs" => %w[build/csrc/inline_rbs_no_rbs.o],
  "emit" => %w[codegen], "inline" => [], "support" => support,
  "variants" => %w[build/csrc-work/main.o build/csrc-work/codegen.o
                   build/csrc-trace/main.o build/csrc-trace/codegen.o build/csrc-trace/emit_trace.o
                   build/csrc-san/main.o build/csrc-san/codegen.o build/csrc-san/inline_rbs.o],
  "share" => %w[build/csrc/main-share-check.o build/csrc/codegen.o],
  "link" => compiler + support + %w[build/libprism.a], "audit" => compiler
}
TuInventory.check(units, groups)
shim = %w[build/win32/sp_win32.o]
TuInventory.check(units, groups.merge(
  "inline" => %w[build/spinel_rbs_extract], "support" => support + shim,
  "link" => groups["link"] + %w[build/csrc/rbs_map.o build/librbs.a] + shim,
  "audit" => compiler + %w[build/csrc/rbs_map.o] + shim
))
%w[core parser no-rbs emit variants share link audit].each do |name|
  rejects(/missing/) { TuInventory.check(units, groups.merge(name => groups[name].drop(1))) }
  rejects(/repeated/) { TuInventory.check(units, groups.merge(name => groups[name] * 2)) }
end
extra = %w[build/csrc/hidden.o]
rejects(/unexpected/) { TuInventory.check(units, groups.merge("link" => groups["link"] + extra)) }
rejects(/support object/) do
  TuInventory.check(units, groups.merge("link" => groups["link"] + extra, "support" => support + extra))
end

# Exercise Make's actual recipes without building or relying on existing objects.
def dry_run(*args)
  env = { "MAKEFLAGS" => nil, "MFLAGS" => nil, "MAKELEVEL" => nil }
  out, status = Open3.capture2e(env, ENV.fetch("MAKE", "make"), "-n", "-B", "SP_SKIP_PROBES=1",
                              "CC=cc", "NO_CCACHE=1", "CFLAGS=", *args)
  abort "make dry run failed: #{out}" unless status.success?
  out.lines.map(&:split).select { |words| words.first == "cc" }
end

# Repeating a prerequisite also catches replacing the ordered list with $^.
inputs = "Makefile mk/gates.mk Makefile"
commands = dry_run("bin/spinel", "SPINEL_LINK_INPUTS=#{inputs}", "SPINEL=bin/spinel",
                   "PLATFORM_LIBS=", "LDFLAGS=", "SPINEL_LDFLAGS=")
abort "compiler link does not use SPINEL_LINK_INPUTS" unless commands.include?("cc #{inputs} -lm -o bin/spinel".split)

# The target-specific flags must reach each compile recipe, including the
# instrumented variants. Derive the expected objects independently of Make.
units = TuOwners.read
emitters = units.select { |_, unit| unit.role == "emit" }
dirs = %w[build/csrc build/csrc-work build/csrc-trace build/csrc-san]
objects = dirs.flat_map { |dir| TuOwners.objects(units, "core", dir) }
expected = dirs.flat_map { |dir| TuOwners.objects(emitters, "core", dir) }
compiles = dry_run(*objects).select { |args| args.include?("-c") }
def outputs(commands)
  commands.map { |args| args.fetch(args.index("-o") + 1) }
end
TuInventory.compare("compiler recipes", outputs(compiles), objects)
flagged = compiles.select { |args| args.include?("-DSP_CODEGEN_TU") }
TuInventory.compare("SP_CODEGEN_TU", outputs(flagged), expected)
puts "tu-ownership-check-test: pass"
