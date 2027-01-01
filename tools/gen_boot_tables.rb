#!/usr/bin/env ruby
# frozen_string_literal: true

# Generate src/boot_tables.inc:
#   1. Entry names (sp_entry_visit) for every builtins/*.rb file and every
#      boot / rides package in src/package_facts.inc, so sp_graph_boot() does
#      not speculatively read and parse ~20 library files on every compile.
#   2. Top-level container instance method names (sp_builtin_def_visit) for
#      builtins/enumerable.rb and the scalar builtin containers (integer,
#      float, comparable, monitor), so sp_graph_builtin_names() needs zero
#      file reads or parses.
#
#   ruby tools/gen_boot_tables.rb            # print the generated C header
#   ruby tools/gen_boot_tables.rb --write    # regenerate src/boot_tables.inc
#   ruby tools/gen_boot_tables.rb --check    # fail when stale (make boot-tables-check)
#
# The generated file is checked in, so normal builds need no Ruby.

require "optparse"
require "prism"

ROOT = File.expand_path("..", __dir__)
OUTPUT = File.join(ROOT, "src/boot_tables.inc")
BUILTIN_CLASSES_H = File.join(ROOT, "lib/sp_builtin_classes.h")
PACKAGE_FACTS_INC = File.join(ROOT, "src/package_facts.inc")

TIME_NATIVE_FORMATS = %w[iso8601 xmlschema httpdate rfc2822 rfc822].freeze
BUILTIN_DEF_CONTAINERS = [
  ["enum", "builtins/enumerable", "builtins/enumerable.rb"],
  ["integer", "builtins/integer", "builtins/integer.rb"],
  ["float", "builtins/float", "builtins/float.rb"],
  ["comparable", "builtins/comparable", "builtins/comparable.rb"],
  ["monitor", "builtins/monitor", "builtins/monitor.rb"],
].freeze

def load_native_classes
  set = {}
  File.read(BUILTIN_CLASSES_H).scan(/X\(\s*[A-Z0-9_]+\s*,\s*"([^"]+)"/) do |m|
    set[m[0]] = true
  end
  set
end

def load_package_libs
  libs = []
  File.read(PACKAGE_FACTS_INC).scan(/X\(\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*([01])\s*,\s*(NULL|"[^"]+")\s*\)/) do |pkg, feat, _boot, rides|
    addon = rides != "NULL"
    rel = File.join("packages", pkg, "#{feat}.rb")
    libs << { lib: feat, path: File.join(ROOT, rel), rel: rel, addon: addon }
  end
  libs
end

def load_builtin_libs
  Dir[File.join(ROOT, "builtins/*.rb")].sort.map do |path|
    stem = File.basename(path, ".rb")
    { lib: "builtins/#{stem}", path: path, rel: "builtins/#{stem}.rb", addon: false }
  end
end

def const_path(node)
  case node
  when Prism::ConstantReadNode
    node.name.to_s
  when Prism::ConstantPathNode
    if node.parent
      p = const_path(node.parent)
      return nil unless p
      "#{p}::#{node.name}"
    else
      node.name.to_s
    end
  end
end

# queue_base_builtin's rows (src/builtin_names.h)
QUEUE_BASES = { "Spinel__Queue" => "Queue", "Spinel__SizedQueue" => "SizedQueue", "Spinel__OpenStruct" => "OpenStruct" }.freeze

def collect_entries(node, ns, addon, native_classes, out)
  return unless node

  case node
  when Prism::ClassNode, Prism::ModuleNode
    own = const_path(node.constant_path)
    return unless own
    full = ns.empty? ? own : "#{ns}::#{own}"
    if (queue = QUEUE_BASES[full])
      out << "u:#{queue}"
      out << "u:Thread::#{queue}" unless queue == "OpenStruct"
      return
    end
    unless native_classes[full]
      out << "c:#{full}"
      return
    end
    if node.is_a?(Prism::ClassNode) && full == "Numeric"
      out << "u:Numeric"
      return
    end
    collect_entries(node.body, full, addon, native_classes, out)
  when Prism::DefNode
    name = node.name.to_s
    unless addon && TIME_NATIVE_FORMATS.include?(name)
      out << "#{name.start_with?('__') ? 'l:' : 'm:'}#{name}"
    end
  when Prism::AliasMethodNode
    if node.new_name.is_a?(Prism::SymbolNode)
      name = node.new_name.unescaped
      unless addon && TIME_NATIVE_FORMATS.include?(name)
        out << "#{name.start_with?('__') ? 'l:' : 'm:'}#{name}"
      end
    end
  when Prism::ConstantWriteNode
    full = ns.empty? ? node.name.to_s : "#{ns}::#{node.name}"
    out << "c:#{full}"
    node.compact_child_nodes.each { |ch| collect_entries(ch, ns, addon, native_classes, out) }
  else
    node.compact_child_nodes.each { |ch| collect_entries(ch, ns, addon, native_classes, out) }
  end
end

def collect_builtin_defs(node, depth, out)
  return unless node

  case node
  when Prism::ClassNode, Prism::ModuleNode
    node.compact_child_nodes.each { |ch| collect_builtin_defs(ch, depth + 1, out) }
  when Prism::DefNode
    out << node.name.to_s if depth == 1 && node.receiver.nil? && node.name
  else
    node.compact_child_nodes.each { |ch| collect_builtin_defs(ch, depth, out) }
  end
end

def c_escape(str)
  '"' + str.gsub("\\", "\\\\\\\\").gsub('"', '\\"') + '"'
end

def c_ident(lib)
  lib.gsub(/[^a-zA-Z0-9_]/, "_")
end

def emit_str_array(out, name, items)
  if items.empty?
    out << "static const char *const #{name}[1] = { NULL };\n"
    return
  end
  out << "static const char *const #{name}[] = {\n"
  line = +"  "
  items.each_with_index do |item, idx|
    tok = c_escape(item) + (idx + 1 < items.length ? "," : "")
    if line.length > 2 && line.length + 1 + tok.length > 100
      out << line << "\n"
      line = +"  #{tok}"
    else
      line << (line.length > 2 ? " " : "") << tok
    end
  end
  out << line << "\n};\n"
end

def generate
  native_classes = load_native_classes
  all_libs = (load_builtin_libs + load_package_libs).sort_by { |l| l[:lib] }

  parsed = {}
  all_libs.each do |l|
    res = Prism.parse_file(l[:path])
    abort "gen_boot_tables.rb: parse error in #{l[:rel]}: #{res.errors.map(&:message).join('; ')}" unless res.errors.empty?
    parsed[l[:lib]] = res.value
  end

  out = +"/* Generated by tools/gen_boot_tables.rb from builtins/, src/package_facts.inc,\n"
  out << "   and lib/sp_builtin_classes.h: do not edit. Run `make boot-tables-regen` after\n"
  out << "   editing builtins/ or boot/rides packages; `make boot-tables-check` fails when\n"
  out << "   this file is stale. */\n\n"

  # 1. Boot / add-on entry-name tables
  meta = []
  all_libs.each do |l|
    entries = []
    # A file may name its entries itself (`# boot-entries: r:Process.detach ...`), where the names its defs give
    # would bring it into programs that only share a method's name.
    listed = File.read(l[:path])[/^# boot-entries:(.*)$/, 1]
    if listed
      entries = listed.split
    else
      collect_entries(parsed[l[:lib]], "", l[:addon], native_classes, entries)
    end
    entries = entries.uniq.sort
    arr_name = "sp_gen_boot_#{c_ident(l[:lib])}"
    emit_str_array(out, arr_name, entries)
    meta << { lib: l[:lib], arr: arr_name, count: entries.length }
  end

  out << "\ntypedef struct { const char *lib; const char *const *entries; int n; } SpBootEntryTable;\n"
  out << "static const SpBootEntryTable sp_gen_boot_tables[] = {\n"
  meta.each do |m|
    out << "  { #{c_escape(m[:lib])}, #{m[:count] > 0 ? m[:arr] : 'NULL'}, #{m[:count]} },\n"
  end
  out << "};\n"
  out << "#define SP_GEN_BOOT_TABLES_N ((int)(sizeof(sp_gen_boot_tables) / sizeof(sp_gen_boot_tables[0])))\n\n"

  # 2. Builtin container top-level instance method names
  BUILTIN_DEF_CONTAINERS.each do |slug, lib, rel|
    defs = []
    if parsed[lib]
      collect_builtin_defs(parsed[lib], 0, defs)
    elsif File.exist?(File.join(ROOT, rel))
      res = Prism.parse_file(File.join(ROOT, rel))
      collect_builtin_defs(res.value, 0, defs) if res.errors.empty?
    end
    emit_str_array(out, "sp_gen_builtin_defs_#{slug}", defs)
    out << "#define SP_GEN_BUILTIN_DEFS_#{slug.upcase}_N #{defs.length}\n"
  end

  out
end

opts = {}
OptionParser.new do |p|
  p.on("--write") { opts[:write] = true }
  p.on("--check") { opts[:check] = true }
end.parse!

text = generate

if opts[:check]
  if File.exist?(OUTPUT) && File.read(OUTPUT) == text
    puts "boot-tables-check: ok (#{load_builtin_libs.length} builtins, #{load_package_libs.length} packages)"
  else
    warn "boot-tables-check: src/boot_tables.inc is stale; regenerate with `make boot-tables-regen`"
    exit 1
  end
elsif opts[:write]
  File.write(OUTPUT, text)
  puts "wrote #{OUTPUT}"
else
  print text
end
