#!/usr/bin/env ruby
# frozen_string_literal: true
# node_fields_check.rb -- static schema check for NodeTable field keys.
#
#   tools/node_fields_check.rb [--staged | --rev REV]
#
# Scans C sources under src/ (.c, .h, .inc) for literal field keys passed to
# NodeTable readers and writers across all four storage namespaces:
#   S (string), I (int), R (ref), A (array).
#
# Enforces two invariants:
#   1. Every read key (TYPE, key) is written with the same TYPE somewhere in
#      src/, or explicitly listed as `indirect` (or `legacy_read`) in
#      tools/node_fields.allow. Catches typos, stale renamed keys (such as
#      removed string flags), and reading a helper name as an AST field.
#   2. Every key used across more than one storage TYPE matches an explicit
#      `cross` entry in tools/node_fields.allow. Catches wrong-namespace reads
#      or writes (such as nt_str on an int field or nt_ref on an array field).
#
# Exit status: 0 clean, 1 on any violation.
require "open3"

ROOT = File.expand_path("..", __dir__)
mode = ARGV[0]
rev = ARGV[1]
abort "usage: node_fields_check.rb [--staged | --rev REV]" if mode == "--rev" && (rev.nil? || rev.empty?)

def git_show(spec)
  out, st = Open3.capture2("git", "-C", ROOT, "show", spec, binmode: true)
  st.success? ? out : nil
end

def read_tree(mode, rev)
  files = {}
  case mode
  when "--staged", "--rev"
    ref = mode == "--staged" ? ":" : "#{rev}:"
    list = mode == "--staged" ? ["ls-files", "--", "src"] : ["ls-tree", "-r", "--name-only", rev, "--", "src"]
    names, st = Open3.capture2("git", "-C", ROOT, *list)
    abort "node-fields-check: git #{list.first} failed" unless st.success?
    names.split("\n").grep(%r{\Asrc/[^/]+\.(c|h|inc)\z}).each do |f|
      files[f] = git_show("#{ref}#{f}") or abort "node-fields-check: cannot read #{ref}#{f}"
    end
    abort "node-fields-check: no source under src/" if files.empty?
    allow = git_show("#{ref}tools/node_fields.allow") or abort "node-fields-check: cannot read #{ref}tools/node_fields.allow"
  else
    abort "usage: node_fields_check.rb [--staged | --rev REV]" if mode
    Dir[File.join(ROOT, "src/*.{c,h,inc}")].sort.each { |p| files["src/" + File.basename(p)] = File.binread(p) }
    allow = File.binread(File.join(ROOT, "tools/node_fields.allow"))
  end
  [files, allow.to_s]
end

# Blank C comments while preserving newlines and leaving string/char literals intact.
STR_LIT = '"[^"\\\\]*(?:\\\\.[^"\\\\]*)*"'
CHR_LIT = "'[^'\\\\]*(?:\\\\.[^'\\\\]*)*'"
COMMENT_OR_STR = %r{//[^\n]*|/\*.*?\*/|#{STR_LIT}|#{CHR_LIT}}m

def strip_comments(text)
  text.gsub(COMMENT_OR_STR) do |m|
    b0 = m.getbyte(0)
    (b0 == 34 || b0 == 39) ? m : m.gsub(/[^\n]/, " ")
  end
end

# Extract the 1-based `aidx`-th argument slice starting just after `(`.
def extract_arg(clean, pos, aidx)
  depth = 0
  arg = 1
  i = pos
  n = clean.bytesize
  in_str = nil
  start_i = (aidx == 1 ? pos : nil)
  while i < n
    b = clean.getbyte(i)
    if in_str
      if b == 92 # \
        i += 2
        next
      elsif b == in_str
        in_str = nil
      end
    else
      if b == 34 || b == 39
        in_str = b
      elsif b == 40 || b == 91 || b == 123 # ( [ {
        depth += 1
      elsif b == 41 || b == 93 || b == 125 # ) ] }
        if depth == 0 && b == 41
          return start_i ? clean.byteslice(start_i, i - start_i) : nil
        end
        depth -= 1 if depth > 0
      elsif b == 44 && depth == 0 # ,
        return start_i ? clean.byteslice(start_i, i - start_i) : nil if arg == aidx
        arg += 1
        start_i = i + 1 if arg == aidx
      end
    end
    i += 1
  end
  nil
end

# Find matching top-level `?` and `:` for a C ternary expression, ignoring nested parens/strings.
def split_ternary(expr)
  depth = 0
  in_str = nil
  q_pos = nil
  q_nest = 0
  i = 0
  n = expr.bytesize
  while i < n
    b = expr.getbyte(i)
    if in_str
      if b == 92
        i += 2
        next
      elsif b == in_str
        in_str = nil
      end
    else
      if b == 34 || b == 39
        in_str = b
      elsif b == 40 || b == 91 || b == 123 # ( [ {
        depth += 1
      elsif b == 41 || b == 93 || b == 125 # ) ] }
        depth -= 1 if depth > 0
      elsif depth == 0
        if b == 63 # ?
          if q_pos.nil?
            q_pos = i
          else
            q_nest += 1
          end
        elsif b == 58 && q_pos # :
          if q_nest == 0
            return [expr.byteslice(q_pos + 1, i - q_pos - 1), expr.byteslice(i + 1, n - i - 1)]
          end
          q_nest -= 1
        end
      end
    end
    i += 1
  end
  nil
end

# Recursively extract string literal outcomes from a plain literal or (nested) ternary.
def key_literals(expr)
  return [] unless expr
  s = expr.strip
  # Strip outer balanced parentheses if they wrap the whole expression.
  while s.start_with?("(") && s.end_with?(")")
    depth = 0
    in_str = nil
    wraps = true
    i = 0
    while i < s.bytesize - 1
      b = s.getbyte(i)
      if in_str
        if b == 92 then i += 2; next
        elsif b == in_str then in_str = nil
        end
      elsif b == 34 || b == 39
        in_str = b
      elsif b == 40
        depth += 1
      elsif b == 41
        depth -= 1
        if depth == 0
          wraps = false
          break
        end
      end
      i += 1
    end
    break unless wraps
    s = s[1..-2].strip
  end
  return [$1] if s =~ /\A"([^"\\]*(?:\\.[^"\\]*)*)"\z/m
  if (branches = split_ternary(s))
    return key_literals(branches[0]) + key_literals(branches[1])
  end
  []
end

def parse_allow(text)
  indirect = {}
  cross = {}
  legacy_read = {}
  text.each_line.with_index(1) do |line, lno|
    s = line.strip
    next if s.empty? || s.start_with?("#")
    parts = s.split(/\s+/, 4)
    kind = parts[0]
    case kind
    when "indirect"
      abort "node_fields.allow:#{lno}: bad indirect entry" unless parts.size >= 4 && %w[S I R A].include?(parts[1])
      indirect[[parts[1], parts[2]]] = parts[3]
    when "cross"
      abort "node_fields.allow:#{lno}: bad cross entry" unless parts.size >= 4
      types = parts[2].split(",").sort
      abort "node_fields.allow:#{lno}: bad types #{parts[2]}" unless types.size >= 2 && types.all? { |t| %w[S I R A].include?(t) }
      cross[parts[1]] = types
    when "legacy_read"
      abort "node_fields.allow:#{lno}: bad legacy_read entry" unless parts.size >= 4 && %w[S I R A].include?(parts[1])
      legacy_read[[parts[1], parts[2]]] = parts[3]
    else
      abort "node_fields.allow:#{lno}: unknown directive #{kind.inspect}"
    end
  end
  [indirect, cross, legacy_read]
end

APIS = {
  "nt_str" => [:read, "S", 3],
  "nt_str_len" => [:read, "S", 3],
  "nt_str_is" => [:read, "S", 3],
  "nt_node_set_str" => [:write, "S", 3],
  "nt_set_str" => [:write, "S", 3],
  "nt_node_swap_str" => [:write, "S", 3],
  "nt_node_restore_str" => [:write, "S", 3],
  "nt_put_str" => [:write, "S", 3],
  "nt_put_str_sym" => [:write, "S", 3],
  "emit_bytes" => [:write, "S", 2],
  "emit_str" => [:write, "S", 2],
  "emit_pm_string" => [:write, "S", 2],
  "emit_const_name" => [:write, "S", 2],
  "nt_int" => [:read, "I", 3],
  "elab_main_history_marked" => [:read, "I", 3],
  "nt_node_set_int" => [:write, "I", 3],
  "nt_put_int" => [:write, "I", 3],
  "emit_int" => [:write, "I", 2],
  "cdef_refuse" => [:write, "I", 3],
  "nt_ref" => [:read, "R", 3],
  "nt_node_set_ref" => [:write, "R", 3],
  "nt_put_ref" => [:write, "R", 3],
  "emit_ref" => [:write, "R", 2],
  "flat_scoped" => [:write, "R", 2],
  "flat_wrap_single_stmt" => [:write, "R", 2],
  "emit_pattern_ref" => [:write, "R", 2],
  "nt_arr" => [:read, "A", 3],
  "nt_node_set_arr" => [:write, "A", 3],
  "nt_arr_splice" => [:write, "A", 3],
  "nt_arr_prepend" => [:write, "A", 3],
  "nt_arr_append" => [:write, "A", 3],
  "nt_arr_insert" => [:write, "A", 3],
  "nt_arr_replace" => [:write, "A", 3],
  "nt_put_arr" => [:write, "A", 3],
  "emit_node_array" => [:write, "A", 2],
  "emit_pattern_array" => [:write, "A", 2],
}.freeze

PARSE_MACROS = {
  "S" => [:write, "S", 1],
  "I" => [:write, "I", 1],
  "R" => [:write, "R", 1],
  "A" => [:write, "A", 1],
}.freeze

files, allow_text = read_tree(mode, rev)
indirect_allow, cross_allow, legacy_allow = parse_allow(allow_text)

reads = Hash.new { |h, k| h[k] = Hash.new { |h2, k2| h2[k2] = [] } }
writes = Hash.new { |h, k| h[k] = Hash.new { |h2, k2| h2[k2] = [] } }
# Implicit writers backed by dedicated NodeTable helpers (nt_put_name_sym, nt_put_content).
writes["name"]["S"] << "implicit"
writes["content"]["S"] << "implicit"

# Skip C string/char literals so patterns inside strings never trigger false matches.
base_pat = /#{STR_LIT}|#{CHR_LIT}|\b(#{APIS.keys.join("|")})\s*\(/m
parse_pat = /#{STR_LIT}|#{CHR_LIT}|\b(#{(APIS.keys + PARSE_MACROS.keys).join("|")})\s*\(/m

files.each do |path, raw|
  clean = strip_comments(raw)
  is_parse = (path == "src/spinel_parse.c")
  map = is_parse ? APIS.merge(PARSE_MACROS) : APIS
  pat = is_parse ? parse_pat : base_pat

  # Precompute newline offsets for fast O(log N) line lookup only on hits
  nl = nil
  clean.scan(pat) do
    fn = $1
    next unless fn
    role, typ, aidx = map[fn]
    pos = $~.end(0)
    expr = extract_arg(clean, pos, aidx)
    keys = key_literals(expr)
    next if keys.empty?
    unless nl
      nl = []
      idx = -1
      nl << idx while (idx = clean.index("\n", idx + 1))
    end
    line = (nl.bsearch_index { |p| p >= pos } || nl.size) + 1
    loc = "#{path}:#{line}"
    keys.each { |k| (role == :read ? reads : writes)[k][typ] << loc }
  end
end

errors = []

# 1. Every read (type, key) must be written with the same type, or allowlisted.
reads.keys.sort.each do |k|
  reads[k].keys.sort.each do |t|
    next if writes[k].key?(t)
    next if indirect_allow.key?([t, k])
    next if legacy_allow.key?([t, k])
    other = writes[k].keys.sort
    hint = other.empty? ? "never written" : "only written as #{other.join(",")}"
    sample = reads[k][t].first(3).join(", ")
    extra = reads[k][t].size > 3 ? " (+#{reads[k][t].size - 3} more)" : ""
    errors << "unwritten read: #{t} #{k.inspect} (#{hint}) at #{sample}#{extra}"
  end
end

# Check stale `indirect` allow entries (must still be read and not directly written).
indirect_allow.each_key do |t, k|
  if writes[k].key?(t)
    errors << "stale allowlist: indirect #{t} #{k.inspect} is now directly written"
  elsif !reads[k].key?(t)
    errors << "stale allowlist: indirect #{t} #{k.inspect} is no longer read"
  end
end

# 2. Cross-type collisions (excluding legacy_read-only namespaces).
all_keys = (reads.keys + writes.keys).uniq.sort
seen_cross = {}
all_keys.each do |k|
  types = (reads[k].keys + writes[k].keys).uniq.reject { |t| !writes[k].key?(t) && legacy_allow.key?([t, k]) }.sort
  next if types.size <= 1
  seen_cross[k] = types
  allowed = cross_allow[k]
  unless allowed == types
    detail = types.map { |t| "#{t}(r=#{reads[k][t].size},w=#{writes[k][t].size})" }.join(" ")
    if allowed
      errors << "cross-type mismatch: #{k.inspect} has #{types.join(",")} (allowlist has #{allowed.join(",")}): #{detail}"
    else
      errors << "cross-type collision: #{k.inspect} used as #{detail}"
    end
  end
end

cross_allow.each_key do |k|
  errors << "stale allowlist: cross #{k.inspect} is no longer multi-type" unless seen_cross.key?(k)
end

if errors.empty?
  puts "node-fields-check: pass (#{all_keys.size} keys, #{indirect_allow.size} indirect, #{cross_allow.size} cross-type)"
  exit 0
end

errors.each { |e| warn "node-fields-check: #{e}" }
exit 1
