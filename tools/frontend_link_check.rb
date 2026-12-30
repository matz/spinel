#!/usr/bin/env ruby
# frozen_string_literal: true
# frontend_link_check.rb -- enforce the link-time frontend -> codegen symbol boundary (#20000).
#
#   tools/frontend_link_check.rb [--root DIR] [--objdir DIR] [--nm CMD] [--allow FILE] [--update] [--quiet] [-- OBJ...]
#
# Inspects compiled compiler objects (explicit OBJ... manifest if passed, else
# all *.o under OBJDIR, default build/csrc) with POSIX `nm -P -g` and finds
# every external symbol defined by codegen*.o that is referenced (undefined,
# including weak undefined w/v) by a Frontend object (any non-codegen
# *.o other than driver/diagnostic objects main.o, emit_trace.o,
# ty_traits_check.o, and *-share-check.o).
#
# Unlike header-only include checks, this catches raw `extern` prototypes
# declared directly in analyze_internal.h or compiler.h without `#include`.
#
# Enforces two invariants:
#   1. Every (object, symbol) reverse link edge is listed in
#      tools/frontend_link.allow. Any new frontend -> codegen symbol reference fails.
#   2. Every entry in tools/frontend_link.allow still exists in the built objects.
#      Stale entries fail so the allowlist shrinks monotonically as #20000
#      severs remaining edges.
#
# Exit status: 0 clean, 1 on any violation.
require "open3"

ROOT = File.expand_path("..", __dir__)
ALLOW_REL = "tools/frontend_link.allow"
EXCLUDED_OBJS = %w[main.o emit_trace.o ty_traits_check.o].freeze
DEFINED_TYPES = %w[T D B S C G R W V].freeze
UNDEF_TYPES = %w[U w v].freeze

root = ROOT
objdir = nil
nm_cmd = ENV["NM"] && !ENV["NM"].empty? ? ENV["NM"] : "nm"
allow_path = nil
update = false
quiet = false
explicit_mode = false
explicit_objs = []

i = 0
while i < ARGV.size
  case ARGV[i]
  when "--root"
    i += 1
    root = ARGV[i]
    abort "frontend-link-check: --root needs a directory" if root.nil? || root.empty?
  when "--objdir"
    i += 1
    objdir = ARGV[i]
    abort "frontend-link-check: --objdir needs a directory" if objdir.nil? || objdir.empty?
  when "--nm"
    i += 1
    nm_cmd = ARGV[i]
    abort "frontend-link-check: --nm needs a command" if nm_cmd.nil? || nm_cmd.empty?
  when "--allow"
    i += 1
    allow_path = ARGV[i]
    abort "frontend-link-check: --allow needs a file" if allow_path.nil? || allow_path.empty?
  when "--update"
    update = true
  when "--quiet"
    quiet = true
  when "--"
    explicit_mode = true
    explicit_objs.concat(ARGV[(i + 1)..])
    break
  else
    abort "usage: frontend_link_check.rb [--root DIR] [--objdir DIR] [--nm CMD] [--allow FILE] [--update] [--quiet] [-- OBJ...]"
  end
  i += 1
end

abort "frontend-link-check: --objdir cannot be combined with explicit object arguments" if objdir && explicit_mode

allow_path ||= File.join(root, ALLOW_REL)

if explicit_mode
  abort "frontend-link-check: -- requires at least one object file" if explicit_objs.empty?
  seen_bases = {}
  all_objs = explicit_objs.uniq.map do |p|
    abort "frontend-link-check: missing object file #{p} (build compiler first)" unless File.file?(p)
    base = File.basename(p)
    abort "frontend-link-check: expected .o object file #{p}" unless base.end_with?(".o")
    abort "frontend-link-check: duplicate object basename #{base} in manifest" if seen_bases[base]
    seen_bases[base] = p
    p
  end.sort
else
  objdir ||= File.join(root, "build/csrc")
  all_objs = Dir[File.join(objdir, "*.o")].sort
  abort "frontend-link-check: no object files found in #{objdir} (build compiler first)" if all_objs.empty?
end

cg_objs = all_objs.select { |p| File.basename(p).start_with?("codegen") }
abort "frontend-link-check: no codegen*.o files found" if cg_objs.empty?

l1_objs = all_objs.reject do |p|
  base = File.basename(p)
  base.start_with?("codegen") || EXCLUDED_OBJS.include?(base) || base.end_with?("-share-check.o")
end

def run_nm(nm_cmd, objs)
  return {} if objs.empty?
  out, err, st = Open3.capture3(nm_cmd, "-P", "-g", *objs, binmode: true)
  abort "frontend-link-check: #{nm_cmd} -P -g failed: #{err.strip}" unless st.success?
  by_obj = Hash.new { |h, k| h[k] = [] }
  cur = objs.size == 1 ? File.basename(objs.first) : nil
  out.each_line do |line|
    line = line.strip
    next if line.empty?
    if line =~ /\A(.+\.o):\s*\z/
      cur = File.basename($1)
      next
    elsif line =~ /\A(.+\.o):\s+(\S+)\s+([A-Za-z])\b/
      by_obj[File.basename($1)] << [$2, $3]
      next
    end
    next unless cur
    parts = line.split(/\s+/)
    next if parts.size < 2 || parts[1].size != 1
    by_obj[cur] << [parts[0], parts[1]]
  end
  by_obj
end

cg_syms = run_nm(nm_cmd, cg_objs)
cg_defs = {}
cg_syms.each do |obj, entries|
  entries.each do |sym, type|
    next unless DEFINED_TYPES.include?(type)
    cg_defs[sym] ||= obj
  end
end

# Detect leading underscore ABI convention (Mach-O / 32-bit Windows PE) from
# known codegen symbols so C names are normalized cleanly across platforms.
prefix = if cg_defs.key?("_codegen_program") && !cg_defs.key?("codegen_program")
           "_"
         elsif !cg_defs.empty? && cg_defs.keys.all? { |s| s.start_with?("_") } && !cg_defs.key?("codegen_program")
           "_"
         else
           ""
         end

normalize = lambda do |sym|
  !prefix.empty? && sym.start_with?(prefix) ? sym.byteslice(prefix.bytesize..) : sym
end

l1_syms = run_nm(nm_cmd, l1_objs)
seen = {}
l1_syms.each do |obj, entries|
  entries.each do |sym, type|
    next unless UNDEF_TYPES.include?(type)
    def_obj = cg_defs[sym]
    next unless def_obj
    csym = normalize.call(sym)
    seen[[obj, csym]] = def_obj
  end
end

if update
  out = +"# tools/frontend_link.allow -- shrinking allowlist for tools/frontend_link_check.rb (#20000).\n"
  out << "#\n"
  out << "# Format:\n"
  out << "#   <frontend.o> <symbol> <defining_codegen.o>\n"
  out << "#\n"
  out << "# Frontend object files must not reference external symbols defined\n"
  out << "# in codegen*.o. Remove entries as #20000 severs each remaining reverse edge.\n"
  seen.keys.sort.each do |obj, sym|
    out << format("%-28s %-36s %s\n", obj, sym, seen[[obj, sym]])
  end
  File.binwrite(allow_path, out)
  puts "frontend-link-check: updated #{allow_path} (#{seen.size} edges across #{seen.keys.map(&:first).uniq.size} objects)" unless quiet
  exit 0
end

abort "frontend-link-check: missing #{allow_path}" unless File.exist?(allow_path)

allowed = {}
errors = []

File.binread(allow_path).each_line.with_index(1) do |line, lineno|
  l = line.sub(/#.*/, "").strip
  next if l.empty?
  parts = l.split(/\s+/, 3)
  if parts.size < 3 || parts[0] !~ /\A[A-Za-z0-9_.-]+\.o\z/ || parts[1] !~ /\A[A-Za-z_][A-Za-z0-9_]*\z/ || parts[2] !~ /\Acodegen[A-Za-z0-9_.-]*\.o\z/
    errors << "#{allow_path}:#{lineno}: malformed entry (expected '<obj.o> <symbol> <codegen*.o>'): #{line.strip}"
    next
  end
  key = [parts[0], parts[1]]
  if allowed.key?(key)
    errors << "#{allow_path}:#{lineno}: duplicate entry for #{parts[0]} -> #{parts[1]}"
  else
    allowed[key] = parts[2]
  end
end

seen.keys.sort.each do |key|
  obj, sym = key
  if !allowed.key?(key)
    errors << "#{obj} references codegen symbol `#{sym}` (defined in #{seen[key]}) -- move shared helper/state to frontend (#20000)"
  elsif allowed[key] != seen[key]
    errors << "#{allow_path}: defining object mismatch for #{obj} #{sym} (allowlist says #{allowed[key]}, actual #{seen[key]})"
  end
end

allowed.keys.sort.each do |key|
  next if seen.key?(key)
  obj, sym = key
  errors << "#{allow_path}: stale entry #{obj} #{sym} (remove now that this reverse link edge is gone)"
end

if errors.empty?
  puts "frontend-link-check: pass (#{seen.size} tracked edge#{'s' unless seen.size == 1} across #{seen.keys.map(&:first).uniq.size} objects)" unless quiet
  exit 0
else
  errors.each { |e| warn "frontend-link-check: FAIL #{e}" }
  exit 1
end
