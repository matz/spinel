#!/usr/bin/env ruby
# frozen_string_literal: true
# lir_boundaries_check.rb -- enforce the architectural boundary checks for LIR (#20000):
#
#   1. Core air gap: src/lir.{h,c}, src/lir_internal.h, src/lir_plan.c, and
#      src/lir_emit.c #include only standard C headers and the compiler-free
#      support headers (lir*.h, sp_buf.h, sp_xalloc.h) -- never compiler.h,
#      types.h, node_table.h, call_plan.h, repr.h, holder.h, builtin_ops.h, etc.
#   2. No Ruby method-name string comparisons in src/codegen_lir_lower.c: every Ruby
#      semantic classification comes from Layer 1 plans via enums/predicates.
#   3. No LIR-only Layer 1 decisions: every function declared at top level in
#      Layer 1 headers that src/codegen_lir_lower.c calls must also have at least one
#      legacy call site outside src/codegen_lir_lower.c (excluding its own definition
#      and any forward declarations).
#   4. Monotonic C-text rewrite pass ceiling: post-emission Buf* text rewrite
#      pass definitions in src/codegen.c may only decrease (ceiling read from
#      cg_text_passes in tools/arch_kpi.baseline).

require_relative "arch_kpi_check"

root = ROOT
i = 0
while i < ARGV.size
  case ARGV[i]
  when "--root"
    i += 1
    root = ARGV[i]
    abort "lir-boundaries-check: --root needs a directory" if root.nil? || root.empty?
  else
    abort "usage: lir_boundaries_check.rb [--root DIR]"
  end
  i += 1
end

errors = []

# ---- 1. Core air gap (both "..." and <...> after stripping comments) ----
CORE_FILES = %w[
  src/lir.h
  src/lir_internal.h
  src/lir.c
  src/lir_plan.c
  src/lir_emit.c
].freeze

ALLOWED_LOCAL_INCLUDES = %w[
  lir.h
  lir_internal.h
  sp_buf.h
  sp_xalloc.h
].freeze

ALLOWED_SYS_INCLUDES = %w[
  stddef.h
  stdint.h
  stdlib.h
  stdio.h
  string.h
  limits.h
  math.h
  float.h
  stdbool.h
  stdarg.h
].freeze

CORE_FILES.each do |rel|
  path = File.join(root, rel)
  unless File.exist?(path)
    errors << "air-gap: missing core file #{rel}"
    next
  end
  strip_comments(splice_c(File.binread(path))).each_line.with_index(1) do |line, lineno|
    if line =~ /\A\s*#\s*include\s*"([^"]+)"/
      inc = $1
      unless ALLOWED_LOCAL_INCLUDES.include?(inc)
        errors << "air-gap: #{rel}:#{lineno}: core file includes forbidden local header \"#{inc}\""
      end
    elsif line =~ /\A\s*#\s*include\s*<([^>]+)>/
      inc = $1
      unless ALLOWED_SYS_INCLUDES.include?(inc)
        errors << "air-gap: #{rel}:#{lineno}: core file includes forbidden header <#{inc}>"
      end
    elsif line =~ /\A\s*(?:#|%:)\s*(?:include|include_next|import)\b/
      errors << "air-gap: #{rel}:#{lineno}: core file uses an include form the check cannot verify"
    end
  end
end

# ---- 2. No Ruby method-name string comparisons in src/codegen_lir_lower.c ----
lower_path = File.join(root, "src/codegen_lir_lower.c")
if File.exist?(lower_path)
  lower_stripped = strip_c(splice_c(File.binread(lower_path)))
else
  errors << "no-name-match: missing src/codegen_lir_lower.c"
  lower_stripped = ""
end

FORBIDDEN_LOWER_CALLS = /\b(?:sp_streq|sp_str_eq|strcmp|strncmp|memcmp|strcasecmp|strncasecmp|nt_name_is[23]?|nt_name_has)\s*\(/
lower_stripped.each_line.with_index(1) do |line, lineno|
  if line =~ FORBIDDEN_LOWER_CALLS
    errors << "no-name-match: src/codegen_lir_lower.c:#{lineno}: raw string/name comparison (`#{Regexp.last_match(0).strip}`)"
  end
end

# ---- 3. No LIR-only Layer 1 decisions ----
LAYER1_HEADERS = %w[
  src/call_plan.h
  src/builtin_ops.h
  src/builtin_names.h
  src/poll_plan.h
  src/repr.h
  src/holder.h
  src/value_pos.h
  src/analyze.h
  src/codegen_call_arms.h
  src/codegen_internal.h
].freeze

DECL_KEYWORDS = (C_KEYWORDS + %w[
  static inline extern const void int char short long unsigned signed float double
]).uniq.freeze

# Extract ONLY top-level (outside braces) function declarations and static inline
# definitions from a stripped header so statements inside inline bodies (like
# free(...), nt_kind(...)) are never misclassified as Layer 1 declarations.
def extract_top_level_decls(stripped)
  names = []
  each_top_level_c_unit(stripped) do |_kind, header, _body, _range|
    parse_c_func_decls(header).each do |fn|
      names << fn unless DECL_KEYWORDS.include?(fn)
    end
  end
  names.uniq
end

l1_decls = {}
LAYER1_HEADERS.each do |hdr|
  path = File.join(root, hdr)
  unless File.exist?(path)
    errors << "layer1-header: missing #{hdr}"
    next
  end
  begin
    extract_top_level_decls(strip_c(splice_c(File.binread(path)))).each do |fn|
      l1_decls[fn] = hdr
    end
  rescue UnbalancedBracesError => e
    errors << "parse-error: #{hdr}: #{e.message}"
  end
end

lower_called = lower_stripped.scan(/\b([A-Za-z_]\w*)\s*\(/).flatten.uniq
l1_called_by_lir = lower_called.select { |fn| l1_decls.key?(fn) }.sort

other_c = {}
Dir[File.join(root, "src/*.c")].sort.each do |p|
  rel = "src/#{File.basename(p)}"
  next if rel.start_with?("src/lir", "src/codegen_lir")
  other_c[rel] = strip_c(splice_c(File.binread(p)))
end

# Also collect inline function bodies defined in non-LIR headers (src/*.h) so
# a Layer 1 query called through a header inline helper that legacy C code
# invokes is recognized as shared, while an uncalled or LIR-only header wrapper
# does not mask a missing legacy caller.
header_inlines = [] # [[wrapper_name, body], ...]
Dir[File.join(root, "src/*.h")].sort.each do |p|
  rel = "src/#{File.basename(p)}"
  next if rel.start_with?("src/lir", "src/codegen_lir")
  src = strip_c(splice_c(File.binread(p)))
  begin
    each_top_level_c_unit(src) do |kind, header, body, _range|
      next unless kind == :def
      parsed = parse_c_func_sig(header)
      header_inlines << [parsed.first, body] if parsed
    end
  rescue UnbalancedBracesError => e
    errors << "parse-error: #{rel}: #{e.message}" unless LAYER1_HEADERS.include?(rel)
  end
end

# Index top-level declarations and definitions in `src` by function name once
# per file so each non-LIR translation unit is walked at most once.
def index_top_level_ranges(src)
  by_fn = Hash.new { |h, k| h[k] = [] }
  each_top_level_c_unit(src) do |_kind, header, _body, range|
    parse_c_func_decls(header).each do |fn|
      by_fn[fn] << range
    end
  end
  by_fn
end

def merge_ranges(ranges)
  return [] if ranges.empty?
  sorted = ranges.sort_by(&:begin)
  merged = [sorted.first]
  sorted[1..].each do |r|
    last = merged.last
    if r.begin <= last.end + 1
      merged[-1] = last.begin..[last.end, r.end].max
    else
      merged << r
    end
  end
  merged
end

def strip_ranges(src, ranges)
  return src if ranges.nil? || ranges.empty?
  out = +""
  pos = 0
  merge_ranges(ranges).each do |r|
    out << src.byteslice(pos, r.begin - pos) if r.begin > pos
    out << " "
    pos = r.end + 1
  end
  out << src.byteslice(pos, src.bytesize - pos) if pos < src.bytesize
  out
end

unit_index = {}
parse_failed = {}
legacy_cache = {}

# Check whether `fn` has a direct legacy caller in `other_c`, excluding both
# `fn`'s own declarations/definitions and `orig_fn`'s (so a mutual `q -> w -> q`
# cycle through a header inline wrapper cannot count `q`'s own body as a legacy
# caller of `q`).
has_direct_legacy_caller = lambda do |fn, orig_fn|
  call_rx = /\b#{Regexp.escape(fn)}\s*\(/
  other_c.any? do |rel, src|
    next false if parse_failed[rel] || !src.match?(call_rx)
    begin
      by_fn = (unit_index[rel] ||= index_top_level_ranges(src))
    rescue UnbalancedBracesError => e
      errors << "parse-error: #{rel}: #{e.message}"
      parse_failed[rel] = true
      next false
    end
    excl = orig_fn == fn ? by_fn[fn] : (by_fn[fn] + by_fn[orig_fn])
    strip_ranges(src, excl).match?(call_rx)
  end
end

has_legacy_caller = lambda do |fn, orig_fn = fn, visited = {}|
  cache_key = [orig_fn, fn]
  return legacy_cache[cache_key] if legacy_cache.key?(cache_key)
  return false if visited[fn]
  root_call = visited.empty?
  visited[fn] = true
  if has_direct_legacy_caller.call(fn, orig_fn)
    legacy_cache[cache_key] = true
    return true
  end
  call_rx = /\b#{Regexp.escape(fn)}\s*\(/
  found = header_inlines.any? do |wrapper, body|
    wrapper != fn && wrapper != orig_fn && body.match?(call_rx) && has_legacy_caller.call(wrapper, orig_fn, visited)
  end
  legacy_cache[cache_key] = found if root_call || found
  found
end

l1_called_by_lir.each do |fn|
  unless has_legacy_caller.call(fn)
    errors << "no-lir-only-decision: `#{fn}` (declared in #{l1_decls[fn]}) has no legacy caller outside src/codegen_lir_lower.c"
  end
end

# ---- 4. C-text rewrite pass ceiling in src/codegen.c ----
baseline_file = File.join(root, BASELINE_PATH)
max_text_passes = nil
if File.exist?(baseline_file)
  max_text_passes = parse_arch_kpi_baseline(File.binread(baseline_file), BASELINE_PATH)["cg_text_passes"]
end
passes = []
cg_path = File.join(root, "src/codegen.c")
if max_text_passes.nil?
  errors << "text-pass-ceiling: cg_text_passes missing from #{BASELINE_PATH}"
elsif !File.exist?(cg_path)
  errors << "text-pass-ceiling: missing src/codegen.c"
elsif !parse_failed["src/codegen.c"]
  cg_stripped = strip_c(splice_c(File.binread(cg_path)))
  begin
    passes = find_text_rewrite_passes(cg_stripped)
    if passes.size > max_text_passes
      errors << "text-pass-ceiling: #{passes.size} C-text rewrite passes in src/codegen.c > ceiling #{max_text_passes} (#{passes.join(', ')})"
    elsif passes.size < max_text_passes
      warn "lir-boundaries-check: C-text rewrite passes improved (#{passes.size} < #{max_text_passes}; tighten cg_text_passes in #{BASELINE_PATH})"
    end
  rescue UnbalancedBracesError => e
    errors << "parse-error: src/codegen.c: #{e.message}"
  end
end

if errors.empty?
  puts "lir-boundaries-check: pass (air-gap clean, 0 name compares in codegen_lir_lower.c, #{l1_called_by_lir.size} shared Layer 1 queries, #{passes.size}/#{max_text_passes} text passes)"
  exit 0
else
  errors.each { |e| warn "lir-boundaries-check: FAIL #{e}" }
  exit 1
end
