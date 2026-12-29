#!/usr/bin/env ruby
# frozen_string_literal: true
# arch_kpi_check.rb -- track and ratchet #7100 Layer 1 and #11391 architectural KPIs.
#
#   tools/arch_kpi_check.rb [--root DIR] [--staged | --rev REV] [--base REV]... [--report] [--update] [--quiet]
#
# Layer 1 (#7100) establishes the rule "analysis decides, codegen prints"
# through shared tables (Repr, CallPlan, HolderRef, builtin_ops, CP_REFUSE),
# and #11391 unifies String's C representation on sp_String *. Many legacy
# bypasses remain in src/codegen*.c (direct comp_ntype/node_is_oint/call_target/
# comp_ivar_index reads, mid-emission infer_* callbacks, post-seal type
# mutations, view_push/view_bind overrides, ad-hoc sp_streq(name, ...) chains,
# codegen unsupported() refusals, and dual-face String macros).
#
# Counts are source occurrences. Reading a representation's type or
# binding an operand can be necessary. Review the decision at the caller.
# Count both temporary AST edits and their restores, including a common
# unwind path. The count need not be even.
#
# This check measures each KPI outside C comments and string literals and
# compares the gated bypass/legacy KPIs against tools/arch_kpi.baseline:
# - Any gated KPI exceeding its baseline fails (exit 1), preventing
#   architectural regression.
# - Any gated KPI below its baseline prints a tightening reminder so cleanup
#   PRs ratchet the ceiling downward monotonically.
# - Report-only KPIs (cg_repr_as_ty, cg_view_push, cg_view_bind) are tracked
#   as --report indicators without hard ceilings, because Layer 1 conversions
#   legitimately move code onto Repr/view mechanisms while lowering legacy
#   bypass counters.
# - --report prints the full scorecard with per-file top offenders.
# - --update rewrites tools/arch_kpi.baseline from the working tree.
#
# With --staged the sources and baseline are read from the git index; with
# --rev REV from that revision (matching tools/route_audit.rb and
# tools/entry_names_check.rb).
#
# With --base REV (and --staged or --rev) the change since REV is judged, not
# the tree: a KPI over its ceiling fails only where the change adds to it, and
# one that the change raises within the ceiling, or a ceiling that it raises,
# is a warning. A merge has two bases, and adds what it adds to both.
# tools/gate.rb check (the pre-commit hook, CI on a pull request) asks so.
require "open3"

ROOT = File.expand_path("..", __dir__)
BASELINE_PATH = "tools/arch_kpi.baseline"
KPI_SOURCE = %r{\Asrc/(?:[^/]+\.c|codegen_internal\.h)\z}

def git_show(root, spec)
  out, st = Open3.capture2("git", "-C", root, "show", spec, binmode: true, err: File::NULL)
  st.success? ? out : nil
end

def read_sources(root, mode, rev)
  files = {}
  case mode
  when "--staged", "--rev"
    ref = mode == "--staged" ? ":" : "#{rev}:"
    list = mode == "--staged" ? ["ls-files", "--", "src"] : ["ls-tree", "-r", "--name-only", rev, "--", "src"]
    names, st = Open3.capture2("git", "-C", root, *list)
    abort "arch-kpi: git #{list.first} failed" unless st.success?
    names.split("\n").grep(KPI_SOURCE).sort.each do |f|
      files[f] = git_show(root, "#{ref}#{f}") or abort "arch-kpi: cannot read #{ref}#{f}"
    end
    baseline = git_show(root, "#{ref}#{BASELINE_PATH}")
  else
    Dir[File.join(root, "src/*.c")].sort.each do |p|
      files["src/#{File.basename(p)}"] = File.binread(p)
    end
    cg_h = File.join(root, "src/codegen_internal.h")
    files["src/codegen_internal.h"] = File.binread(cg_h) if File.exist?(cg_h)
    bp = File.join(root, BASELINE_PATH)
    baseline = File.exist?(bp) ? File.binread(bp) : nil
  end
  [files, baseline]
end

# Remove C backslash-newline line splices before token classification.
def splice_c(src)
  src.b.gsub(/\\\r?\n/, "")
end

# Non-backtracking C comment/string tokenizer (preserves newlines).
STRING_OR_COMMENT_RX = %r{"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|/\*[^*]*\*+(?:[^/*][^*]*\*+)*/|//[^\n]*}

def strip_comments(src)
  src.b.gsub(STRING_OR_COMMENT_RX) { |t| t.start_with?("/") ? t.gsub(/[^\n]/, " ") : t }
end

def strip_c(src)
  src.b.gsub(STRING_OR_COMMENT_RX) { |t| t.gsub(/[^\n]/, " ") }
end

C_KEYWORDS = %w[if else while for switch return sizeof do case typedef struct enum union].freeze

# Count C functions exceeding `limit` lines in a comment/string-stripped file,
# matching Gate.functions (opening '{' through column-0 '}').
def count_big_functions(stripped, limit = 1000)
  big = 0
  start = nil
  pending = false
  stripped.each_line.with_index(1) do |line, i|
    if start.nil?
      if pending
        if line.include?("{")
          start = i unless line.include?("}")
          pending = false
        elsif line.include?(";")
          pending = false
        end
      elsif line =~ /\A(?=[A-Za-z_])[^;=]*?\b(\w+)\s*\(/ && !C_KEYWORDS.include?($1)
        if line.include?("{")
          start = i unless line.include?("}")
        elsif !line.include?(";")
          pending = true
        end
      end
    elsif line.start_with?("}")
      big += 1 if (i - start + 1) > limit
      start = nil
    end
  end
  big
end

# A pure store writes the field. Closing parentheses before the equals
# sign need care: (r.as_ty) is a target, but *slot(r.as_ty) and
# *(table + r.as_ty) use the field to compute the address.
def count_type_projections(src)
  reads = 0
  src.scan(/\brepr_as_ty\s*\(|(?:\.|->)\s*as_ty\b(?!\s*=(?!=))/) do
    field = Regexp.last_match
    if (store = /\G((?:\s*\))+)\s*=(?!=)/.match(src, field.end(0)))
      depth = store[1].count(")")
      next if field.pre_match.match?(/(?:\A|[^\w\s)\]])\s*(?:\(\s*){#{depth}}\w+(?:\s*(?:\.|->)\s*\w+)*\s*\z/)
    end
    reads += 1
  end
  reads
end

class UnbalancedBracesError < StandardError; end

def strip_c_attributes(raw_sig)
  s = raw_sig.dup
  loop do
    prev = s
    s = s.gsub(/\b__attribute__\s*\(\((?:[^()]|\([^()]*\))*\)\)/, " ")
    break if s == prev
  end
  s
end

# Parse a top-level C function definition header into
# [fn_name, param_and_suffix], or nil if it is not a function signature.
# Strips leading/inline __attribute__((...)) blocks before locating the
# parameter list so attributed definitions resolve to the real function name
# rather than "__attribute__".
def parse_c_func_sig(raw_sig)
  s = strip_c_attributes(raw_sig).gsub(/\s+/, " ").strip
  return nil if s.empty? || s =~ /\Atypedef\b/ || s.include?("=") || !s.include?("(")
  prefix, rest = s.split("(", 2)
  return nil unless prefix =~ /\b([A-Za-z_]\w*)\s*\z/
  fn = $1
  return nil if C_KEYWORDS.include?(fn)
  [fn, "(" + rest]
end

def split_top_level_delim(str, delim)
  parts = []
  cur = +""
  pdepth = 0
  bdepth = 0
  cdepth = 0
  qdepth = 0
  track_q = (delim == ",")
  str.each_char do |ch|
    case ch
    when "("
      pdepth += 1
      cur << ch
    when ")"
      pdepth -= 1 if pdepth > 0
      cur << ch
    when "["
      bdepth += 1
      cur << ch
    when "]"
      bdepth -= 1 if bdepth > 0
      cur << ch
    when "{"
      cdepth += 1
      cur << ch
    when "}"
      cdepth -= 1 if cdepth > 0
      cur << ch
    when "?"
      qdepth += 1 if track_q && pdepth == 0 && bdepth == 0 && cdepth == 0
      cur << ch
    when ":"
      qdepth -= 1 if track_q && pdepth == 0 && bdepth == 0 && cdepth == 0 && qdepth > 0
      cur << ch
    else
      if ch == delim && pdepth == 0 && bdepth == 0 && cdepth == 0 && qdepth == 0
        parts << cur
        cur = +""
      else
        cur << ch
      end
    end
  end
  parts << cur
  parts
end

def split_top_level_commas(str)
  split_top_level_delim(str, ",")
end

def split_top_level_semis(str)
  split_top_level_delim(str, ";")
end

# Parse all function declarator names from a top-level C declaration or
# definition header, including grouped declarations like
# `int other(void), review_lir_only(int x);`.
def parse_c_func_decls(raw_sig)
  s = strip_c_attributes(raw_sig).gsub(/\s+/, " ").strip
  return [] if s.empty? || s =~ /\Atypedef\b/ || !s.include?("(")
  names = []
  split_top_level_commas(s).each do |part|
    next if part.include?("=") || !part.include?("(")
    prefix = part.split("(", 2).first
    next unless prefix =~ /\b([A-Za-z_]\w*)\s*\z/
    fn = $1
    names << fn unless C_KEYWORDS.include?(fn)
  end
  names.uniq
end

# Walk top-level C declarations and brace-delimited definitions in a
# comment/string-stripped, line-spliced C source. Yields:
#   [:decl, header, nil, start_idx..end_idx]
#   [:def,  header, body, start_idx..end_idx]
# Handles multiple items per line (e.g. `int a(void); int b(void);`,
# `struct S { int x; }; int fn(void);`, `} static void f(Buf *b) {`).
# Raises UnbalancedBracesError if brace nesting is incomplete (e.g. across
# conditional #if/#else openings) so callers never report a clean count after
# an incomplete parse.
def each_top_level_c_unit(stripped)
  # Blank out preprocessor directives while preserving byte offsets.
  src = stripped.b.gsub(/^[ \t]*#[^\n]*/) { |m| " " * m.bytesize }
  i = 0
  depth = 0
  unit_start = 0
  body_start = nil
  while (pos = src.index(/[;{}]/, i))
    ch = src.getbyte(pos)
    if ch == 59 # ';'
      if depth == 0
        header = src.byteslice(unit_start, pos - unit_start)
        lead = header[/\A\s*/].bytesize
        yield :decl, header, nil, (unit_start + lead)..pos
        unit_start = pos + 1
      end
    elsif ch == 123 # '{'
      body_start = pos if depth == 0
      depth += 1
    else # '}'
      raise UnbalancedBracesError, "unexpected closing brace at byte #{pos}" if depth == 0
      depth -= 1
      if depth == 0
        header = src.byteslice(unit_start, body_start - unit_start)
        lead = header[/\A\s*/].bytesize
        yield :def,
              header,
              src.byteslice(body_start + 1, pos - body_start - 1),
              (unit_start + lead)..pos
        unit_start = pos + 1
      end
    end
    i = pos + 1
  end
  raise UnbalancedBracesError, "unclosed brace depth #{depth} at EOF" unless depth == 0
end

# Extract local pointer declarators (including comma-separated lists like
# `Buf *c, *d = b;` or `char *p, *q = b->p;`) from a function body.
# Returns [all_declared_names, [[name, init_rhs], ...], body_without_decl_stars],
# where `body_without_decl_stars` removes the declarator `*` tokens from matched
# pointer declarations so `, *ob = ...` is never mistaken for a dereference write.
def collect_local_ptr_decls(body, base_type_rx, skip_const_pointee:)
  names = []
  inits = []
  decl_rx = /\b((?:(?:const|unsigned|signed|volatile|restrict)\s+)*)(?:#{base_type_rx})\b(\s*(?:const\b\s*)?)(?=\*\s*[A-Za-z_])([^;{}]+);/
  cleaned = body.gsub(decl_rx) do |full|
    lead_q = Regexp.last_match(1)
    trail_q = Regexp.last_match(2)
    rest = Regexp.last_match(3)
    const_pointee = lead_q.match?(/\bconst\b/) || trail_q.match?(/\bconst\b/)
    parts = split_top_level_commas(rest)
    if !(skip_const_pointee && const_pointee)
      parts.each do |item|
        next unless item =~ /\A\s*\*\s*(?:(?:const|restrict|volatile)\s+)*([A-Za-z_]\w*)(?:\s*=\s*(.*))?\z/m
        v = $1
        rhs = $2
        names << v
        inits << [v, rhs] if rhs
      end
    end
    stripped_parts = parts.map { |item| item.sub(/\A(\s*)\*/, '\1 ') }
    full.sub(rest) { stripped_parts.join(",") }
  end
  [names.uniq, inits, cleaned]
end

# Helper: check whether statement text `stmt` (and its declarator-star-cleaned
# twin `stmt_clean`) mutates any buffer in `live_buf` or data pointer in `live_ptr`.
def stmt_mutates_buf?(stmt, stmt_clean, live_buf, live_ptr)
  assign_op = /(?:(?<![=!<>])=(?!=)|(?:[-+*\/%&|^]|<<|>>)=)/
  mut_op = /(?:#{assign_op}|\+\+|--)/
  return true if stmt.match?(/\b(?:buf_erase|buf_erase_ranges|buf_insert_at)\s*\(/)
  live_buf.each do |p|
    q = Regexp.escape(p)
    return true if stmt_clean.match?(/(?:\A|\belse\b|[^A-Za-z0-9_\s])\s*\*\s*#{q}\s*=(?!=)/) ||
                   stmt.match?(/\b#{q}\s*->\s*(?:p|len)\s*#{mut_op}/) ||
                   stmt.match?(/(?:\+\+|--)\s*#{q}\s*->\s*len\b/) ||
                   stmt.match?(/\b#{q}\s*->\s*p\s*\[[^\]]*\]\s*#{mut_op}/) ||
                   stmt.match?(/\b(?:memmove|memcpy|memset)\s*\(\s*[^,;]*\b#{q}\s*->\s*p\b/)
  end
  live_ptr.each do |p|
    q = Regexp.escape(p)
    return true if stmt.match?(/\b#{q}\s*\[[^\]]*\]\s*#{mut_op}/) ||
                   stmt_clean.match?(/(?:\A|\belse\b|[^A-Za-z0-9_\s])\s*\*\s*(?:\(\s*#{q}(?:\s*[+-][^)=;,]*)?\s*\)|#{q})\s*#{assign_op}/) ||
                   stmt.match?(/\(\s*\*\s*#{q}\s*\)\s*(?:\+\+|--)/) ||
                   stmt.match?(/(?:\+\+|--)\s*\*\s*#{q}\b/) ||
                   stmt.match?(/\b(?:memmove|memcpy|memset)\s*\(\s*[^,;]*\b#{q}\b/)
  end
  false
end

# Split a stripped function body into ordered [depth, text] segments bounded by
# ';', '{', and '}' outside parentheses (so `for (init; cond; step)` stays one
# non-killable header segment).
def body_stmt_segments(body)
  segs = []
  depth = 0
  pdepth = 0
  start = 0
  i = 0
  while (pos = body.index(/[;{}()]/, i))
    ch = body.getbyte(pos)
    if ch == 40 # '('
      pdepth += 1
    elsif ch == 41 # ')'
      pdepth -= 1 if pdepth > 0
    elsif ch == 59 # ';'
      if pdepth == 0
        segs << [depth, body.byteslice(start, pos - start + 1)]
        start = pos + 1
      end
    elsif ch == 123 # '{'
      seg = body.byteslice(start, pos - start)
      segs << [depth, seg] unless seg.strip.empty?
      depth += 1
      start = pos + 1
    else # '}'
      seg = body.byteslice(start, pos - start)
      segs << [depth, seg] unless seg.strip.empty?
      depth -= 1 if depth > 0
      start = pos + 1
    end
    i = pos + 1
  end
  if start < body.bytesize
    seg = body.byteslice(start, body.bytesize - start)
    segs << [depth, seg] unless seg.strip.empty?
  end
  segs
end

# Extract the assignment-expression RHS starting at byte offset `pos` in byte
# string `expr_b`, stopping at an enclosing comma/semicolon, unmatched closing
# delimiter, or enclosing ternary `:` at nesting depth 0.
def extract_assign_rhs(expr_b, pos)
  pdepth = 0
  bdepth = 0
  cdepth = 0
  qdepth = 0
  i = pos
  n = expr_b.bytesize
  while i < n
    ch = expr_b.getbyte(i)
    case ch
    when 40 then pdepth += 1 # '('
    when 41 # ')'
      break if pdepth == 0
      pdepth -= 1
    when 91 then bdepth += 1 # '['
    when 93 # ']'
      break if bdepth == 0
      bdepth -= 1
    when 123 then cdepth += 1 # '{'
    when 125 # '}'
      break if cdepth == 0
      cdepth -= 1
    when 44 # ','
      break if pdepth == 0 && bdepth == 0 && cdepth == 0 && qdepth == 0
    when 59 # ';'
      break if pdepth == 0 && bdepth == 0 && cdepth == 0
    when 63 # '?'
      qdepth += 1 if pdepth == 0 && bdepth == 0 && cdepth == 0
    when 58 # ':'
      if pdepth == 0 && bdepth == 0 && cdepth == 0
        break if qdepth == 0
        qdepth -= 1
      end
    end
    i += 1
  end
  expr_b.byteslice(pos, i - pos)
end

# Yield each `[lhs, rhs]` embedded plain assignment to any variable in `var_alt`,
# with `rhs` bounded to its own assignment expression (never crossing commas).
def each_embedded_assign(expr, var_alt)
  return if var_alt.nil? || var_alt.empty?
  expr_b = expr.b
  rx = /(?<!\.|->)\b(#{var_alt})\s*(?<![=!<>])=(?!=)/
  pos = 0
  while (m = rx.match(expr_b, pos))
    lhs = m[1]
    rhs_start = m.end(0)
    yield lhs, extract_assign_rhs(expr_b, rhs_start)
    pos = rhs_start
  end
end

# Reduce an expression to its value-producing operand(s) by repeatedly unwrapping
# outer parentheses, taking the final operand of top-level comma expressions,
# stripping leading C pointer casts, taking the RHS of a top-level plain
# assignment, and splitting top-level ternary `cond ? t : f` into `[t, f]`.
def expr_result_operands(expr)
  s = expr.b.strip
  loop do
    parts = split_top_level_commas(s)
    if parts.size > 1
      s = parts.last.strip
      next
    end
    if s.start_with?("(") && s.end_with?(")")
      pdepth = 0
      wraps_all = true
      (0...(s.bytesize - 1)).each do |k|
        ch = s.getbyte(k)
        pdepth += 1 if ch == 40
        pdepth -= 1 if ch == 41
        if pdepth == 0
          wraps_all = false
          break
        end
      end
      if wraps_all
        s = s.byteslice(1, s.bytesize - 2).strip
        next
      end
    end
    if s =~ /\A\(\s*[A-Za-z_][A-Za-z0-9_\s]*\*(?:\s*(?:const|volatile|restrict|\*))*\s*\)\s*(.+)\z/m
      s = $1.strip
      next
    end
    if s =~ /\A[A-Za-z_]\w*\s*(?<![=!<>])=(?!=)\s*(.+)\z/m
      s = $1.strip
      next
    end
    # Split top-level ternary `cond ? then_expr : else_expr` into its value arms.
    pdepth = 0
    bdepth = 0
    cdepth = 0
    q_pos = nil
    c_pos = nil
    qdepth = 0
    (0...s.bytesize).each do |k|
      ch = s.getbyte(k)
      case ch
      when 40 then pdepth += 1
      when 41 then pdepth -= 1 if pdepth > 0
      when 91 then bdepth += 1
      when 93 then bdepth -= 1 if bdepth > 0
      when 123 then cdepth += 1
      when 125 then cdepth -= 1 if cdepth > 0
      when 63 # '?'
        if pdepth == 0 && bdepth == 0 && cdepth == 0
          if q_pos.nil?
            q_pos = k
          else
            qdepth += 1
          end
        end
      when 58 # ':'
        if pdepth == 0 && bdepth == 0 && cdepth == 0 && q_pos
          if qdepth == 0
            c_pos = k
            break
          else
            qdepth -= 1
          end
        end
      end
    end
    if q_pos && c_pos
      t_arm = s.byteslice(q_pos + 1, c_pos - q_pos - 1)
      f_arm = s.byteslice(c_pos + 1, s.bytesize - c_pos - 1)
      return expr_result_operands(t_arm) + expr_result_operands(f_arm)
    end
    break
  end
  [s]
end

# Return true if `rhs` evaluates `->p` on an operand whose value resolves to a live Buf*.
def rhs_reads_live_buf_p?(rhs, live_buf)
  return false if live_buf.empty?
  live_rx = /(?<!\.|->)\b(?:#{live_buf.map { |v| Regexp.escape(v) }.join('|')})\b/
  s = rhs.b
  pos = 0
  while (m = /->\s*p\b/.match(s, pos))
    arrow = m.begin(0)
    pos = m.end(0)
    j = arrow - 1
    j -= 1 while j >= 0 && [32, 9, 10, 13].include?(s.getbyte(j))
    next if j < 0
    ch = s.getbyte(j)
    if ch == 41 # ')'
      pdepth = 1
      k = j - 1
      while k >= 0 && pdepth > 0
        c = s.getbyte(k)
        pdepth += 1 if c == 41
        pdepth -= 1 if c == 40
        k -= 1
      end
      next unless pdepth == 0
      open_paren = k + 1
      prev = open_paren - 1
      prev -= 1 while prev >= 0 && [32, 9, 10, 13].include?(s.getbyte(prev))
      if prev >= 0 && s.getbyte(prev).chr =~ /[A-Za-z0-9_]/
        args = s.byteslice(open_paren + 1, j - open_paren - 1)
        return true if args.match?(live_rx)
      else
        vals = expr_result_operands(s.byteslice(open_paren, j - open_paren + 1))
        return true if vals.any? { |v| v.match?(live_rx) }
      end
    elsif ch == 93 # ']'
      bdepth = 1
      k = j - 1
      while k >= 0 && bdepth > 0
        c = s.getbyte(k)
        bdepth += 1 if c == 93
        bdepth -= 1 if c == 91
        k -= 1
      end
      next unless bdepth == 0
      base_end = k
      base_end -= 1 while base_end >= 0 && [32, 9, 10, 13].include?(s.getbyte(base_end))
      prefix = base_end >= 0 ? s.byteslice(0, base_end + 1) : ""
      return true if prefix =~ /(?<!\.|->)\b([A-Za-z_]\w*)\z/ && live_buf.include?($1)
    else
      prefix = s.byteslice(0, j + 1)
      return true if prefix =~ /(?<!\.|->)\b([A-Za-z_]\w*)\z/ && live_buf.include?($1)
    end
  end
  false
end

# Blank out `[...]` subscript interiors (leaving `[]`) so expressions used only
# as array indices (e.g. `&scratch[b->p[0]]`, `&scratch[(void)b->p, 0]`) do not
# contribute pointer provenance while `&b->p[idx]` and `bufs[i]->p` keep theirs.
def strip_subscript_exprs(expr)
  out = +""
  bdepth = 0
  expr.each_char do |ch|
    if ch == "["
      out << ch if bdepth == 0
      bdepth += 1
    elsif ch == "]"
      if bdepth > 0
        bdepth -= 1
        out << ch if bdepth == 0
      else
        out << ch
      end
    elsif bdepth == 0
      out << ch
    end
  end
  out
end

def rhs_aliases_live_buf?(rhs, live_buf)
  return false if live_buf.empty?
  live_rx = /(?<!\.|->)\b(?:#{live_buf.map { |v| Regexp.escape(v) }.join('|')})\b/
  expr_result_operands(rhs).any? { |v| strip_subscript_exprs(v).match?(live_rx) }
end

def rhs_aliases_live_ptr?(rhs, live_buf, live_ptr, fresh_copy_rx)
  ptr_rx = live_ptr.empty? ? nil : /(?<!\.|->)\b(?:#{live_ptr.map { |v| Regexp.escape(v) }.join('|')})\b/
  expr_result_operands(rhs).any? do |v|
    v_base = strip_subscript_exprs(v)
    next false if v_base.match?(fresh_copy_rx)
    rhs_reads_live_buf_p?(v_base, live_buf) || (ptr_rx && v_base.match?(ptr_rx))
  end
end

# Conservatively add any embedded alias assignments inside `expr` (e.g.
# `(out = b)->p`, `(p = b->p, b)`, or chained `c = d = b`) to `live_buf` / `live_ptr`.
def scan_embedded_aliases(expr, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
  loop do
    before_b = live_buf.size
    before_p = live_ptr.size
    each_embedded_assign(expr, lbuf_alt) do |lhs, rhs|
      if rhs_aliases_live_buf?(rhs, live_buf)
        live_buf << lhs unless live_buf.include?(lhs)
      end
    end
    each_embedded_assign(expr, lptr_alt) do |lhs, rhs|
      if rhs_aliases_live_ptr?(rhs, live_buf, live_ptr, fresh_copy_rx)
        live_ptr << lhs unless live_ptr.include?(lhs)
      end
    end
    break if live_buf.size == before_b && live_ptr.size == before_p
  end
end

# Capture loop-scoped pointer declarations in a `for (init; ...)` header along
# with their outer live-alias membership so outer bindings are restored on exit.
def for_init_decl_scope(stmt, live_buf, live_ptr)
  fh = extract_for_header(stmt)
  return nil unless fh
  init_cl = fh[0][0]
  return nil unless init_cl && !init_cl.strip.empty?
  init_buf_decls, = collect_local_ptr_decls(init_cl + ";", "Buf", skip_const_pointee: false)
  init_ptr_decls, = collect_local_ptr_decls(init_cl + ";", "char|uint8_t|void", skip_const_pointee: true)
  return nil if init_buf_decls.empty? && init_ptr_decls.empty?
  [
    init_buf_decls,
    init_buf_decls.select { |v| live_buf.include?(v) },
    init_ptr_decls,
    init_ptr_decls.select { |v| live_ptr.include?(v) }
  ]
end

def restore_for_decl_scope(scope, live_buf, live_ptr)
  return unless scope
  init_buf_decls, saved_buf, init_ptr_decls, saved_ptr = scope
  init_buf_decls.each do |v|
    if saved_buf.include?(v)
      live_buf << v unless live_buf.include?(v)
    else
      live_buf.delete(v)
    end
  end
  init_ptr_decls.each do |v|
    if saved_ptr.include?(v)
      live_ptr << v unless live_ptr.include?(v)
    else
      live_ptr.delete(v)
    end
  end
end

# Evaluate one statement segment (in execution order across comma-separated
# expressions): check mutations against the live alias state at each point and
# update `live_buf` / `live_ptr`. Returns true if any expression mutates a live
# Buf* or derived data pointer.
# Unconditional alias kills are permitted only when `can_kill` is true, `depth == 0`,
# the statement ends with ';', has no enclosing control-flow prefix/label, and the
# comma item itself is a plain non-chained assignment without short-circuit/ternary ops.
# For `for (init; cond; step)[ tail]` statements, `for_phase` selects:
#   :entry — run `init` once (allowing kill if unconditional at depth 0), `cond`,
#            and `tail` (used when a braced `{ ... }` body follows as next segments)
#   :cycle — run `step`, `cond`, and `tail` (never re-running `init`), with `can_kill = false`
#   :all   — run `init` once (allowing kill if unconditional at depth 0), `cond`,
#            then cycle `tail`, `step`, and `cond` to fixed point
# Split a `for (init; cond; step)[ tail]` statement into [inner_clauses, tail_or_nil].
def extract_for_header(stmt)
  return nil unless stmt =~ /\A\s*for\s*\(/
  lp = stmt.index("(")
  pdepth = 0
  rp = nil
  (lp...stmt.bytesize).each do |k|
    ch = stmt.getbyte(k)
    if ch == 40 # '('
      pdepth += 1
    elsif ch == 41 # ')'
      pdepth -= 1
      if pdepth == 0
        rp = k
        break
      end
    end
  end
  return nil unless rp
  inner = stmt.byteslice(lp + 1, rp - lp - 1)
  tail = stmt.byteslice(rp + 1, stmt.bytesize - rp - 1)
  [split_top_level_semis(inner), tail.strip.empty? ? nil : tail]
end

def eval_stmt_segment(stmt, stmt_clean, depth, can_kill, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx, for_phase: :all)
  if (fh = extract_for_header(stmt))
    clauses, tail = fh
    fh_clean = extract_for_header(stmt_clean)
    clean_clauses = fh_clean ? fh_clean[0] : clauses
    clean_tail = fh_clean ? fh_clean[1] : tail
    init_cl, cond_cl, step_cl = clauses[0], clauses[1], clauses[2]
    cinit_cl, ccond_cl, cstep_cl = clean_clauses[0], clean_clauses[1], clean_clauses[2]
    if for_phase == :entry || for_phase == :all
      self_scope = (for_phase == :all && can_kill && depth == 0) ? for_init_decl_scope(stmt, live_buf, live_ptr) : nil
      if init_cl && !init_cl.strip.empty?
        return true if eval_stmt_segment(init_cl + ";", (cinit_cl || init_cl) + ";", depth, can_kill && depth == 0, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
      end
      if cond_cl && !cond_cl.strip.empty?
        return true if eval_stmt_segment(cond_cl + ";", (ccond_cl || cond_cl) + ";", depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
      end
      if for_phase == :entry
        if tail
          return true if eval_stmt_segment(tail, clean_tail || tail, depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
        end
      elsif tail || (step_cl && !step_cl.strip.empty?)
        loop do
          before_b = live_buf.size
          before_p = live_ptr.size
          if tail
            return true if eval_stmt_segment(tail, clean_tail || tail, depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
          end
          if step_cl && !step_cl.strip.empty?
            return true if eval_stmt_segment(step_cl + ";", (cstep_cl || step_cl) + ";", depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
          end
          if cond_cl && !cond_cl.strip.empty?
            return true if eval_stmt_segment(cond_cl + ";", (ccond_cl || cond_cl) + ";", depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
          end
          break if live_buf.size == before_b && live_ptr.size == before_p
        end
      end
      restore_for_decl_scope(self_scope, live_buf, live_ptr)
    else
      if step_cl && !step_cl.strip.empty?
        return true if eval_stmt_segment(step_cl + ";", (cstep_cl || step_cl) + ";", depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
      end
      if cond_cl && !cond_cl.strip.empty?
        return true if eval_stmt_segment(cond_cl + ";", (ccond_cl || cond_cl) + ";", depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
      end
      if tail
        return true if eval_stmt_segment(tail, clean_tail || tail, depth, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
      end
    end
    return false
  end

  _, stmt_buf_inits, = collect_local_ptr_decls(stmt, "Buf", skip_const_pointee: false)
  _, stmt_ptr_inits, = collect_local_ptr_decls(stmt, "char|uint8_t|void", skip_const_pointee: true)
  ends_with_semi = stmt.match?(/;\s*\z/)
  enclosing_uncond = can_kill && depth == 0 && ends_with_semi &&
                     !stmt.match?(/\A\s*(?:(?:if|else|while|for|do|switch|case|default)\b|[A-Za-z_]\w*\s*:)/)

  if !stmt_buf_inits.empty? || !stmt_ptr_inits.empty?
    stmt_buf_inits.each do |lhs, rhs|
      scan_embedded_aliases(rhs, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
      if rhs_aliases_live_buf?(rhs, live_buf)
        live_buf << lhs unless live_buf.include?(lhs)
      elsif enclosing_uncond
        live_buf.delete(lhs)
      end
    end
    stmt_ptr_inits.each do |lhs, rhs|
      scan_embedded_aliases(rhs, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
      if rhs_aliases_live_ptr?(rhs, live_buf, live_ptr, fresh_copy_rx)
        live_ptr << lhs unless live_ptr.include?(lhs)
      elsif enclosing_uncond
        live_ptr.delete(lhs)
      end
    end
    return stmt_mutates_buf?(stmt, stmt_clean, live_buf, live_ptr)
  end

  stmt_no_semi = stmt.sub(/;\s*\z/, "")
  clean_no_semi = stmt_clean.sub(/;\s*\z/, "")
  comma_items = split_top_level_commas(stmt_no_semi)
  clean_items = split_top_level_commas(clean_no_semi)

  comma_items.each_with_index do |item, ci|
    item_clean = clean_items[ci] || item
    return true if stmt_mutates_buf?(item, item_clean, live_buf, live_ptr)

    item_can_kill = enclosing_uncond && !item.match?(/&&|\|\||\?/)
    if !lbuf_alt.empty? && item_can_kill &&
       item =~ /\A\s*(#{lbuf_alt})\s*(?<![=!<>])=(?!=)\s*(.+)\z/m &&
       !$2.match?(/(?<![=!<>])=(?!=)/)
      lhs, rhs = $1, $2
      if rhs_aliases_live_buf?(rhs, live_buf)
        live_buf << lhs unless live_buf.include?(lhs)
      else
        live_buf.delete(lhs)
      end
    elsif lptr_alt && item_can_kill &&
          item =~ /\A\s*(#{lptr_alt})\s*(?<![=!<>])=(?!=)\s*(.+)\z/m &&
          !$2.match?(/(?<![=!<>])=(?!=)/)
      lhs, rhs = $1, $2
      if rhs_aliases_live_ptr?(rhs, live_buf, live_ptr, fresh_copy_rx)
        live_ptr << lhs unless live_ptr.include?(lhs)
      else
        live_ptr.delete(lhs)
      end
    else
      scan_embedded_aliases(item, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx)
    end

    return true if stmt_mutates_buf?(item, item_clean, live_buf, live_ptr)
  end
  false
end

# Identify post-emission C-text rewrite functions in a comment/string-stripped
# C file by behavior rather than function name: any top-level function that
# calls buf_erase/buf_erase_ranges/buf_insert_at or mutates a Buf* parameter's
# buffer in place (directly or through live local Buf* / mutable data pointer
# aliases, invalidating aliases after unconditional reassignment).
def find_text_rewrite_passes(stripped)
  passes = []
  fresh_copy_rx = /\b(?:sp_x)?strn?dup\s*\(/
  raw_b = stripped.b
  each_top_level_c_unit(stripped) do |kind, header, body, range|
    next unless kind == :def
    parsed = parse_c_func_sig(header)
    next unless parsed
    fn_name, param_part = parsed
    buf_params = param_part.scan(/\bBuf\s*\*\s*(?:const\s+)?([A-Za-z_]\w*)/).flatten.uniq
    if buf_params.empty?
      passes << fn_name if body.match?(/\b(?:buf_erase|buf_erase_ranges|buf_insert_at)\s*\(/)
      next
    end
    local_buf_decls, _, body_no_buf = collect_local_ptr_decls(body, "Buf", skip_const_pointee: false)
    local_ptr_decls, _, body_clean = collect_local_ptr_decls(body_no_buf, "char|uint8_t|void", skip_const_pointee: true)
    all_buf_names = (buf_params + local_buf_decls).uniq
    lbuf_alt = all_buf_names.map { |v| Regexp.escape(v) }.join("|")
    lptr_alt = local_ptr_decls.empty? ? nil : local_ptr_decls.map { |v| Regexp.escape(v) }.join("|")

    # Disable unconditional depth-0 kills when preprocessor conditionals or
    # goto jumps could bypass a reassignment; with goto, also run the whole
    # body to fixed point so backward jumps revisit earlier writes.
    raw_unit = raw_b.byteslice(range)
    has_goto = body.match?(/\bgoto\b/)
    can_kill = !raw_unit.match?(/^[ \t]*#\s*(?:if|ifdef|ifndef|elif|else|endif)\b/) && !has_goto

    live_buf = buf_params.dup
    live_ptr = []
    segs = body_stmt_segments(body)
    clean_segs = body_stmt_segments(body_clean)
    mutates = false

    if has_goto
      loop do
        before_b = live_buf.size
        before_p = live_ptr.size
        segs.each_with_index do |(d_j, s_j), j|
          sc_j = clean_segs[j] ? clean_segs[j][1] : s_j
          if eval_stmt_segment(s_j, sc_j, d_j, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx, for_phase: :all)
            mutates = true
            break
          end
        end
        break if mutates || (live_buf.size == before_b && live_ptr.size == before_p)
      end
    else
      idx = 0
      pending_for_scope = nil
      while idx < segs.size && !mutates
        depth, stmt = segs[idx]
        if depth == 0
          stmt_clean = clean_segs[idx] ? clean_segs[idx][1] : stmt
          has_following_block = (idx + 1 < segs.size && segs[idx + 1][0] > 0) && !stmt.match?(/;\s*\z/)
          pending_for_scope = (can_kill && has_following_block) ? for_init_decl_scope(stmt, live_buf, live_ptr) : nil
          phase = has_following_block ? :entry : :all
          mutates = true if eval_stmt_segment(stmt, stmt_clean, 0, can_kill, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx, for_phase: phase)
          idx += 1
        else
          # After a depth-0 `for` header (whose `init` already ran once above)
          # or `while` header, cycle the body followed by the header's
          # step/cond (or trailing `do { ... } while (...)` cond) to fixed point.
          blk_start = idx
          idx += 1 while idx < segs.size && segs[idx][0] > 0
          blk_end = idx
          hdr_idx = (blk_start > 0 && segs[blk_start - 1][0] == 0 &&
                     !segs[blk_start - 1][1].match?(/;\s*\z/) &&
                     segs[blk_start - 1][1].match?(/\b(?:for|while)\s*\(/)) ? blk_start - 1 : nil
          tail_while_idx = (blk_end < segs.size && segs[blk_end][0] == 0 &&
                            segs[blk_end][1].match?(/\A\s*while\s*\(/)) ? blk_end : nil
          loop do
            before_b = live_buf.size
            before_p = live_ptr.size
            (blk_start...blk_end).each do |j|
              d_j, s_j = segs[j]
              sc_j = clean_segs[j] ? clean_segs[j][1] : s_j
              if eval_stmt_segment(s_j, sc_j, d_j, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx, for_phase: :all)
                mutates = true
                break
              end
            end
            break if mutates
            if hdr_idx
              s_h = segs[hdr_idx][1]
              sc_h = clean_segs[hdr_idx] ? clean_segs[hdr_idx][1] : s_h
              if eval_stmt_segment(s_h, sc_h, 0, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx, for_phase: :cycle)
                mutates = true
                break
              end
            end
            if tail_while_idx
              s_w = segs[tail_while_idx][1]
              sc_w = clean_segs[tail_while_idx] ? clean_segs[tail_while_idx][1] : s_w
              if eval_stmt_segment(s_w, sc_w, 0, false, lbuf_alt, lptr_alt, live_buf, live_ptr, fresh_copy_rx, for_phase: :cycle)
                mutates = true
                break
              end
            end
            break if live_buf.size == before_b && live_ptr.size == before_p
          end
          restore_for_decl_scope(pending_for_scope, live_buf, live_ptr)
          pending_for_scope = nil
        end
      end
    end
    passes << fn_name if mutates
  end
  passes.uniq.sort
end

def parse_arch_kpi_baseline(baseline_text, path = BASELINE_PATH)
  baseline = {}
  baseline_text.each_line.with_index(1) do |line, lineno|
    l = line.sub(/#.*/, "").strip
    next if l.empty?
    key, val = l.split(/\s+/, 2)
    abort "arch-kpi: invalid baseline line #{lineno} in #{path}: #{line.strip}" if val.nil? || !val.match?(/\A\d+\z/)
    baseline[key] = val.to_i
  end
  baseline
end

KPIS = [
  # #7100 Layer 1: Analysis decides, codegen prints
  {
    key: "cg_infer_calls",
    group: "layer1",
    scope: :codegen_c,
    desc: "infer_type/infer_subtree/infer_call/an_builtin_answer callbacks in codegen",
    rx: /\b(?:infer_type|infer_subtree|infer_call|an_builtin_answer(?:_form)?)\s*\(/
  },
  {
    key: "cg_comp_ntype",
    group: "layer1",
    scope: :codegen_c,
    desc: "comp_ntype() reads in codegen bypassing Repr",
    rx: /\bcomp_ntype\s*\(/
  },
  {
    key: "cg_settled",
    group: "layer1",
    scope: :codegen_c,
    desc: "comp_ntype_settled() reads in codegen",
    rx: /\bcomp_ntype_settled\s*\(/
  },
  {
    key: "cg_repr_as_ty",
    group: "layer1",
    scope: :codegen_c,
    report_only: true,
    desc: "storage type reads via repr_as_ty() or the as_ty field",
    fn: method(:count_type_projections)
  },
  {
    key: "cg_node_create",
    group: "layer1",
    scope: :codegen_c,
    desc: "node construction, cloning or import in codegen",
    rx: /\b(?:ast_\w+|nt_(?:new_(?!table\b)\w+|clone_subtree|import_subtree))\s*\(/
  },
  {
    key: "cg_node_mut",
    group: "layer1",
    scope: :codegen_c,
    desc: "node setters, replacements, swaps and restores in codegen",
    rx: /\bnt_(?:(?:node_)?set_(?!pass\b)\w+|node_(?:swap_str|restore_str|reset(?:_keep_loc)?)|
             (?:mark|clear)_builtin_call|pass_flag_(?:set|clear)|pass_flags_copy|
             scope_locals_set|decl_in|local_facts_from|rekey_scope|paren_peel|
             origin_set|const_id_(?:set|clear)|add_load_cands|note_dropped_target|
             put_(?!(?:source_file|file(?:_defers|_tier)?)\b)\w+|replace_\w+|copy_(?:refs|arrs|loc)|range_set_excl|str_freeze|subtree_blank|swap_nodes|truncate)\s*\(/x
  },
  {
    key: "cg_node_is_oint",
    group: "layer1",
    scope: :codegen_c,
    desc: "node_is_oint() / node_has_oint_form() reads in codegen bypassing Repr",
    rx: /\bnode_(?:is_oint|has_oint_form)\s*\(/
  },
  {
    key: "cg_call_target",
    group: "layer1",
    scope: :codegen_c,
    desc: "call_target() lookups in codegen bypassing CallPlan",
    rx: /\bcall_target\s*\(/
  },
  {
    key: "cg_holder_bypass",
    group: "layer1",
    scope: :codegen_c,
    desc: "direct ivar/cvar/gvar/const lookups in codegen bypassing HolderRef",
    rx: /\b(?:comp_ivar_index|comp_inst_ivar_index|comp_class_ivar_index|comp_attr_ivar_index|comp_cvar_index|comp_gvar|comp_const|comp_const_at)\s*\(/
  },
  {
    key: "cg_type_mut",
    group: "layer1",
    scope: :codegen_c,
    desc: "comp_set_ntype() / lv_set_storage_type() mutations in codegen",
    rx: /\b(?:comp_set_ntype|lv_set_storage_type)\s*\(/
  },
  {
    key: "cg_view_push",
    group: "layer1",
    scope: :codegen_c,
    report_only: true,
    desc: "view_push*() overrides in codegen",
    rx: /\bview_push[a-z_]*\s*\(/
  },
  {
    key: "cg_view_bind",
    group: "layer1",
    scope: :codegen_c,
    report_only: true,
    desc: "view_bind*() text overrides in codegen",
    rx: /\bview_bind[a-z_]*\s*\(/
  },
  {
    key: "cg_unsupported",
    group: "layer1",
    scope: :codegen_c,
    desc: "unsupported() refusals remaining in codegen instead of CP_REFUSE",
    rx: /\bunsupported\s*\(/
  },
  {
    key: "cg_name_streq",
    group: "layer1",
    scope: :codegen_c,
    desc: "sp_streq(name/nm/..., ...) dispatch chains in codegen bypassing builtin_ops",
    rx: /\bsp_streq\s*\(\s*(?:name|nm|mn|cn|mname)\s*,/
  },
  {
    key: "cg_gc_root",
    group: "layer1",
    scope: :codegen_c,
    keep_strings: true,
    desc: "manual SP_GC_ROOT*() sites emitted by codegen",
    rx: /\bSP_GC_ROOT[A-Z_]*\s*\(/
  },
  {
    key: "cg_globals",
    group: "layer1",
    scope: :cg_header,
    desc: "g_* emission globals declared in src/codegen_internal.h",
    rx: /(?:^\s*#define\s+g_[A-Za-z0-9_]+|\bextern\b[^;]*\bg_[A-Za-z0-9_]+)/
  },
  {
    key: "src_big_funcs",
    group: "layer1",
    scope: :all_c,
    preserve_lines: true,
    desc: "C functions exceeding 1,000 lines across src/*.c",
    fn: ->(stripped) { count_big_functions(stripped, 1000) }
  },
  {
    key: "cg_text_passes",
    group: "layer2",
    scope: :codegen_main_c,
    desc: "post-emission C-text rewrite passes in src/codegen.c",
    fn: ->(stripped) { find_text_rewrite_passes(stripped).size }
  },
  # #11391 Single String C representation (sp_String *)
  {
    key: "cg_one_held",
    group: "string",
    scope: :codegen_c,
    desc: "g_one_held references in codegen",
    rx: /\bg_one_held\b/
  },
  {
    key: "cg_sp_str_to",
    group: "string",
    scope: :codegen_c,
    keep_strings: true,
    desc: "SP_STR_TO / one_str_to_open sites in codegen",
    rx: /\b(?:SP_STR_TO|one_str_to_open)\b/
  },
  {
    key: "cg_dual_face_h",
    group: "string",
    scope: :codegen_c,
    desc: "emit_ctype_h / emit_unbox_text_h / emit_coerce_text_h dual-face helpers in codegen",
    rx: /\bemit_(?:ctype|unbox_text|coerce_text)_h\b/
  }
].freeze

# The counts of each KPI in files ({ path => source }): { key => { path => count } }.
def measure(files, kpis)
  spliced = Hash.new { |h, f| h[f] = splice_c(files[f]) }
  stripped = Hash.new { |h, f| h[f] = strip_c(spliced[f]) }
  stripped_lines = Hash.new { |h, f| h[f] = strip_c(files[f]) }
  no_comments = Hash.new { |h, f| h[f] = strip_comments(spliced[f]) }
  codegen_c = files.keys.grep(%r{\Asrc/codegen.*\.c\z}).sort
  all_c = files.keys.grep(%r{\Asrc/.*\.c\z}).sort
  kpis.to_h do |k|
    targets = case k[:scope]
              when :codegen_c      then codegen_c
              when :codegen_main_c then files.key?("src/codegen.c") ? ["src/codegen.c"] : []
              when :cg_header      then files.key?("src/codegen_internal.h") ? ["src/codegen_internal.h"] : []
              when :all_c          then all_c
              end
    counts = targets.to_h do |f|
      src = k[:keep_strings] ? no_comments[f] : k[:preserve_lines] ? stripped_lines[f] : stripped[f]
      begin
        n = k[:fn] ? k[:fn].call(src) : src.scan(k[:rx]).size
      rescue UnbalancedBracesError => e
        abort "arch-kpi: FAIL #{k[:key]}: cannot parse #{f} (#{e.message})"
      end
      [f, n]
    end
    [k[:key], counts]
  end
end

# What the change since base adds to each gated KPI: { key => { path => added } }, from the files that differ.
def added_since(root, mode, rev, base, files, kpis)
  names, st = Open3.capture2("git", "-C", root, "diff", "--name-only", "--no-renames",
                             *(mode == "--staged" ? ["--cached", base] : [base, rev]), "--", "src")
  abort "arch-kpi: git diff against #{base} failed" unless st.success?
  changed = names.split("\n").grep(KPI_SOURCE)
  before = measure(changed.to_h { |f| [f, git_show(root, "#{base}:#{f}")] }.compact, kpis)
  counts = measure(files.slice(*changed), kpis)
  kpis.to_h do |k|
    key = k[:key]
    [key, changed.to_h { |f| [f, counts[key].fetch(f, 0) - before[key].fetch(f, 0)] }.reject { |_, n| n.zero? }]
  end
end

if __FILE__ == $PROGRAM_NAME
  root = ROOT
  mode = nil
  rev = nil
  report = false
  update = false
  quiet = false
  bases = []

  i = 0
  while i < ARGV.size
    case ARGV[i]
    when "--root"
      i += 1
      root = ARGV[i]
      abort "arch-kpi: --root needs a directory" if root.nil? || root.empty?
    when "--staged"
      abort "usage: arch_kpi_check.rb [--root DIR] [--staged | --rev REV] [--base REV]... [--report] [--update] [--quiet]" if mode
      mode = "--staged"
    when "--rev"
      abort "usage: arch_kpi_check.rb [--root DIR] [--staged | --rev REV] [--base REV]... [--report] [--update] [--quiet]" if mode
      mode = "--rev"
      i += 1
      rev = ARGV[i]
      abort "arch-kpi: --rev needs a revision" if rev.nil? || rev.empty?
    when "--base"
      i += 1
      bases << ARGV[i]
      abort "arch-kpi: --base needs a revision" if ARGV[i].nil? || ARGV[i].empty?
    when "--report"
      report = true
    when "--update"
      update = true
    when "--quiet"
      quiet = true
    else
      abort "usage: arch_kpi_check.rb [--root DIR] [--staged | --rev REV] [--base REV]... [--report] [--update] [--quiet]"
    end
    i += 1
  end

  abort "arch-kpi: --update only applies to the working tree" if update && mode
  abort "arch-kpi: --update cannot be combined with --report" if update && report
  abort "arch-kpi: --base needs --staged or --rev" if !bases.empty? && mode.nil?

  files, baseline_text = read_sources(root, mode, rev)
  gated_kpis = KPIS.reject { |k| k[:report_only] }
  report_only_keys = KPIS.select { |k| k[:report_only] }.map { |k| k[:key] }

  if bases.empty?
    counts = measure(files, KPIS.reject { |k| k[:report_only] && !report })
    measured = counts.transform_values { |pf| pf.values.sum }
    per_file = counts.transform_values do |pf|
      pf.reject { |_, n| n.zero? }.map { |f, n| [File.basename(f), n] }.sort_by { |name, n| [-n, name] }
    end
  end

  if update
    out = +"# tools/arch_kpi.baseline -- monotonic ceilings for #7100 Layer 1 and #11391 KPIs.\n"
    out << "# Checked by `tools/arch_kpi_check.rb` (`make arch-kpi-check`, part of `gate-props`).\n"
    out << "# Only lower these numbers; never raise them without explicit architectural justification.\n"
    out << "# Report-only indicators (not gated): #{report_only_keys.join(', ')}.\n"
    gated_kpis.each do |k|
      out << format("%-20s %6d  # %s\n", k[:key], measured[k[:key]], k[:desc])
    end
    dst = File.join(root, BASELINE_PATH)
    abort "arch-kpi: missing directory #{File.dirname(dst)}" unless Dir.exist?(File.dirname(dst))
    File.binwrite(dst, out)
    puts "arch-kpi: updated #{BASELINE_PATH}" unless quiet
    exit 0
  end

  abort "arch-kpi: missing #{BASELINE_PATH} (run `ruby tools/arch_kpi_check.rb --update`)" unless baseline_text

  baseline = parse_arch_kpi_baseline(baseline_text, BASELINE_PATH)

  unless bases.empty?
    added = bases.map { |b| added_since(root, mode, rev, b, files, gated_kpis) }
    raised_from = bases.map { |b| parse_arch_kpi_baseline(git_show(root, "#{b}:#{BASELINE_PATH}").to_s, BASELINE_PATH) }
    failed = false
    gated_kpis.each do |k|
      key = k[:key]
      ceiling = baseline[key]
      if ceiling.nil?
        warn "arch-kpi: FAIL #{key}: missing from #{BASELINE_PATH}"
        next failed = true
      end
      old = raised_from.map { |r| r[key] }
      warn "arch-kpi: ceiling of #{key} raised #{old.max} -> #{ceiling}: say why in the pull request" if old.all? && ceiling > old.max
      by = added.map { |a| a[key] }.min_by { |a| a.values.sum }
      n = by.values.sum
      next unless n.positive?
      where = by.select { |_, v| v.positive? }.sort_by { |f, v| [-v, f] }.map { |f, v| "#{f} +#{v}" }.join(", ")
      total = measure(files, [k])[key].values.sum   # (the whole tree only for a count that grew)
      over = total > ceiling
      failed ||= over
      next if quiet && !over
      warn "arch-kpi: #{'FAIL ' if over}#{key}: this change adds #{n} (#{where}), #{total} of #{ceiling} -- #{k[:desc]}"
    end
    puts "arch-kpi-check: pass (nothing added over a ceiling)" unless failed || quiet
    exit(failed ? 1 : 0)
  end

  regressions = []
  improvements = []

  gated_kpis.each do |k|
    key = k[:key]
    cur = measured[key]
    base = baseline[key]
    if base.nil?
      regressions << "#{key}: missing from #{BASELINE_PATH} (current=#{cur})"
    elsif cur > base
      regressions << "#{key}: #{cur} > ceiling #{base} (+#{cur - base}) -- #{k[:desc]}"
    elsif cur < base
      improvements << "#{key}: #{cur} < ceiling #{base} (#{cur - base})"
    end
  end

  if report
    puts format("%-18s %7s %7s %7s  %s", "KPI", "CURRENT", "CEILING", "DELTA", "TOP FILES")
    puts "-" * 96
    KPIS.each do |k|
      key = k[:key]
      cur = measured[key]
      top = per_file[key].first(3).map { |f, n| "#{f}:#{n}" }.join(", ")
      if k[:report_only]
        puts format("%-18s %7d %7s %7s  %s", key, cur, "report", "-", top)
      elsif baseline[key].nil?
        puts format("%-18s %7d %7s %7s  %s", key, cur, "missing", "-", top)
      else
        base = baseline[key]
        delta = cur - base
        ds = delta.zero? ? "0" : format("%+d", delta)
        puts format("%-18s %7d %7d %7s  %s", key, cur, base, ds, top)
      end
    end
  end

  improvements.each { |m| warn "arch-kpi: improved #{m} (tighten #{BASELINE_PATH})" } unless report || quiet
  regressions.each { |m| warn "arch-kpi: FAIL #{m}" }

  if regressions.empty?
    puts "arch-kpi-check: pass (#{gated_kpis.size} KPIs within ceiling, #{report_only_keys.size} report-only)" unless report || quiet
    exit 0
  else
    exit 1
  end
end
