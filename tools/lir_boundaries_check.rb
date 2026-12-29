#!/usr/bin/env ruby
# frozen_string_literal: true
# lir_boundaries_check.rb -- enforce the architectural boundary checks for LIR (#20000):
#
#   1. Core air gap: src/lir.{h,c}, src/lir_internal.h, src/lir_plan.c, and
#      src/lir_emit.c #include only standard C headers and the compiler-free
#      support headers (lir*.h, sp_buf.h, sp_xalloc.h) -- never compiler.h,
#      types.h, node_table.h, call_plan.h, repr.h, holder.h, builtin_ops.h, etc.
#   2. No Ruby method-name string comparisons in src/lir_lower.c: every Ruby
#      semantic classification comes from Layer 1 plans via enums/predicates.
#   3. No LIR-only Layer 1 decisions: every function declared at top level in
#      Layer 1 headers that src/lir_lower.c calls must also have at least one
#      legacy call site outside src/lir_lower.c (excluding its own definition
#      and any forward declarations).
#   4. Monotonic C-text rewrite pass ceiling: post-emission Buf* text rewrite
#      pass definitions in src/codegen.c may only decrease (ceiling = MAX_TEXT_PASSES).

ROOT = File.expand_path("..", __dir__)

STRING_OR_COMMENT_RX = %r{"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|/\*[^*]*\*+(?:[^/*][^*]*\*+)*/|//[^\n]*}

def strip_comments(src)
  src.b.gsub(/\\\r?\n/, "").gsub(STRING_OR_COMMENT_RX) { |t| t.start_with?("/") ? t.gsub(/[^\n]/, " ") : t }
end

def strip_c(src)
  src.b.gsub(/\\\r?\n/, "").gsub(STRING_OR_COMMENT_RX) { |t| t.gsub(/[^\n]/, " ") }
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
  path = File.join(ROOT, rel)
  unless File.exist?(path)
    errors << "air-gap: missing core file #{rel}"
    next
  end
  strip_comments(File.read(path)).each_line.with_index(1) do |line, lineno|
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
    end
  end
end

# ---- 2. No Ruby method-name string comparisons in src/lir_lower.c ----
lower_path = File.join(ROOT, "src/lir_lower.c")
lower_stripped = strip_c(File.read(lower_path))

FORBIDDEN_LOWER_CALLS = /\b(?:sp_streq|sp_str_eq|strcmp|strncmp|memcmp|strcasecmp|strncasecmp|nt_name_is[23]?|nt_name_has)\s*\(/
lower_stripped.each_line.with_index(1) do |line, lineno|
  if line =~ FORBIDDEN_LOWER_CALLS
    errors << "no-name-match: src/lir_lower.c:#{lineno}: raw string/name comparison (`#{Regexp.last_match(0).strip}`)"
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

C_KEYWORDS = %w[
  if else while for switch return sizeof do case typedef struct enum union
  static inline extern const void int char short long unsigned signed float double
].freeze

# Extract ONLY top-level (outside braces) function declarations and static inline
# definitions from a stripped header so statements inside inline bodies (like
# free(...), nt_kind(...)) are never misclassified as Layer 1 declarations.
def extract_top_level_decls(stripped)
  names = []
  depth = 0
  buf = +""
  stripped.each_line do |line|
    trimmed = line.strip
    if depth == 0 && trimmed.start_with?("#")
      buf.clear
      next
    end
    prev_depth = depth
    opens = line.count("{")
    closes = line.count("}")
    if prev_depth == 0
      # Keep only the portion before the first '{' if a definition opens on this line.
      head = opens > 0 ? line.split("{", 2).first : line
      buf << " " << head
      if head.include?(";") || opens > 0
        stmt = buf.gsub(/\s+/, " ").strip
        buf.clear
        # Match function prototype or definition header (allowing trailing __attribute__(...)).
        if stmt !~ /\Atypedef\b/ && stmt !~ /=/ &&
           stmt =~ /\b([A-Za-z_]\w*)\s*\([^()]*\)\s*(?:__attribute__\s*\(\(.*?\)\)\s*)?(?:;|\z)/
          fn = $1
          names << fn unless C_KEYWORDS.include?(fn)
        end
      end
    end
    depth += opens - closes
    depth = 0 if depth < 0
  end
  names.uniq
end

l1_decls = {}
LAYER1_HEADERS.each do |hdr|
  extract_top_level_decls(strip_c(File.read(File.join(ROOT, hdr)))).each do |fn|
    l1_decls[fn] = hdr
  end
end

lower_called = lower_stripped.scan(/\b([A-Za-z_]\w*)\s*\(/).flatten.uniq
l1_called_by_lir = lower_called.select { |fn| l1_decls.key?(fn) }.sort

other_c = {}
Dir[File.join(ROOT, "src/*.c")].sort.each do |p|
  rel = "src/#{File.basename(p)}"
  next if rel.start_with?("src/lir")
  other_c[rel] = strip_c(File.read(p))
end

# Strip every top-level declaration and full column-0 definition body of `fn`
# from `src` (across all non-LIR files, so neither prototypes nor self-recursion
# nor unowned definitions can masquerade as a legacy caller).
def strip_decls_and_def(src, fn)
  lines = src.lines
  out = []
  def_rx = /\A[A-Za-z_][^;=\n]*\b#{Regexp.escape(fn)}\s*\(/
  depth = 0
  skipping_body = false
  pending_sig = false
  lines.each do |line|
    if skipping_body
      depth += line.count("{") - line.count("}")
      skipping_body = false if depth <= 0
      depth = 0 if depth < 0
      next
    end
    if pending_sig
      if line.include?("{")
        pending_sig = false
        depth = line.count("{") - line.count("}")
        skipping_body = true if depth > 0
      elsif line.include?(";")
        pending_sig = false
      end
      next
    end
    if depth == 0 && line =~ def_rx
      if line.include?("{")
        depth = line.count("{") - line.count("}")
        skipping_body = true if depth > 0
        next
      elsif line.include?(";")
        next
      else
        pending_sig = true
        next
      end
    end
    depth += line.count("{") - line.count("}")
    depth = 0 if depth < 0
    out << line
  end
  out.join
end

l1_called_by_lir.each do |fn|
  call_rx = /\b#{Regexp.escape(fn)}\s*\(/
  has_legacy_caller = other_c.any? do |_rel, src|
    next false unless src.match?(call_rx)
    strip_decls_and_def(src, fn).match?(call_rx)
  end
  unless has_legacy_caller
    errors << "no-lir-only-decision: `#{fn}` (declared in #{l1_decls[fn]}) has no legacy caller outside src/lir_lower.c"
  end
end

# ---- 4. C-text rewrite pass ceiling in src/codegen.c ----
MAX_TEXT_PASSES = 13
cg_stripped = strip_c(File.read(File.join(ROOT, "src/codegen.c")))
text_pass_rx = /^static\s+(?:void|int)\s+([A-Za-z_]\w*(?:_take_back|_insert|_strip_marks|_frame_build_with_context|_block_table|_reanchor|_rewrite)|cdefer_finish|gc_wb_cells|poll_pure_split|wrap_root_context)\s*\([^;{]*\bBuf\s*\*[^;{]*\{/
passes = cg_stripped.scan(text_pass_rx).flatten.uniq.sort
if passes.size > MAX_TEXT_PASSES
  errors << "text-pass-ceiling: #{passes.size} C-text rewrite passes in src/codegen.c > ceiling #{MAX_TEXT_PASSES} (#{passes.join(', ')})"
elsif passes.size < MAX_TEXT_PASSES
  warn "lir-boundaries-check: C-text rewrite passes improved (#{passes.size} < #{MAX_TEXT_PASSES}; tighten MAX_TEXT_PASSES in tools/lir_boundaries_check.rb)"
end

if errors.empty?
  puts "lir-boundaries-check: pass (air-gap clean, 0 name compares in lir_lower.c, #{l1_called_by_lir.size} shared Layer 1 queries, #{passes.size}/#{MAX_TEXT_PASSES} text passes)"
  exit 0
else
  errors.each { |e| warn "lir-boundaries-check: FAIL #{e}" }
  exit 1
end
