#!/usr/bin/env ruby
# frozen_string_literal: true

# Generate the uniform arms of the value-position iterator (src/value_pos.c)
# from tools/value_edges.yml, the annotation of which child of each Prism
# node carries the node's own value.
#
#   ruby tools/gen_value_edges.rb            # print the arms
#   ruby tools/gen_value_edges.rb --write    # regenerate src/value_pos_arms.inc
#   ruby tools/gen_value_edges.rb --check    # fail when the annotation and
#                                            # Prism's config.yml disagree, the
#                                            # generated file is stale, or a
#                                            # hand-written arm is missing
#                                            # (make value-edges-check)
#
# The generated file is checked in, so a build needs no Ruby (the way
# src/builtin_arity.inc is). --check reads the pinned Prism gem's
# vendor/prism/config.yml (PRISM_CONFIG names another), which `make deps`
# fetches and the repository does not keep; run it after a PRISM_VERSION bump
# or a change to the annotation.
#
# What it emits: one `case NK_<kind>:` per entry whose role is `wrapper` or
# `branch` (see the head of the annotation) into src/value_pos_arms.inc, the
# arms of the downward step, and the same entries read the other way (is a
# child one of the value fields) into src/value_pos_edges.inc, the arms of the
# upward one. The `hand` entries are written in value_pos.c; --check demands a
# `case NK_<kind>:` in vp_step for each non-write hand entry, a match in
# vp_write_kind / nt_nk_traits (src/node_table.c) for each `up: write` entry,
# and a `case NK_<kind>:` in vp_up_hand unless the entry says `up: climb` or
# `up: write`. The file's other switches over node kinds (the jump-target
# fact's) answer other questions and are not read.

require "yaml"
require "optparse"

ROOT = File.expand_path("..", __dir__)
EDGES = File.join(ROOT, "tools/value_edges.yml")
CONFIG = ENV["PRISM_CONFIG"] || File.join(ROOT, "vendor/prism/config.yml")
OUTPUT = File.join(ROOT, "src/value_pos_arms.inc")
OUTPUT_UP = File.join(ROOT, "src/value_pos_edges.inc")
ITERATOR = File.join(ROOT, "src/value_pos.c")
NODE_TABLE_C = File.join(ROOT, "src/node_table.c")
NODE_TABLE_H = File.join(ROOT, "src/node_table.h")

ROLES = %w[wrapper branch hand].freeze
GATES = %w[IF UNLESS CASE CASE_IN BEGIN_PLAIN BEGIN_CLAUSES RESCUE_MOD LOGIC].freeze
# How a `hand` entry is read upward (vp_climb): `climb` the climb itself reads
# the arm (the arguments of a jump), `write` the write rule of vp_up_hand; no
# `up` key means a `case NK_<kind>:` in vp_up_hand.
UPS = %w[climb write].freeze

# A field as the annotation spells it: `f`, `f.*` (every element of a list),
# `f.last` (the last element) or `f.*.g` (the field g of every element); a
# trailing `?` says that an absent node is no position at all (a missing rescue
# successor re-raises), where otherwise it is a nil.
Field = Struct.new(:name, :mode, :sub, :opt) do
  def list? = mode != :one
end

def parse_field(text)
  opt = text.end_with?("?")
  field = parse_spelling(text.delete_suffix("?"))
  field.opt = opt
  field
end

def parse_spelling(text)
  case text
  when /\A(\w+)\.\*\z/ then Field.new($1, :all)
  when /\A(\w+)\.\*\.(\w+)\z/ then Field.new($1, :arms, $2)
  when /\A(\w+)\.last\z/ then Field.new($1, :last)
  when /\A(\w+)\z/ then Field.new($1, :one)
  else abort "#{EDGES}: bad field spelling #{text.inspect}"
  end
end

# YAML.safe_load_file keeps the last of a repeated key, so a node annotated
# twice would pass for annotated once. Walk the parse tree instead and name
# every mapping key that repeats in its mapping, with its line.
def repeated_keys(node, found = [])
  if node.is_a?(Psych::Nodes::Mapping)
    seen = {}
    node.children.each_slice(2) do |k, _|
      next unless k.is_a?(Psych::Nodes::Scalar)
      found << "#{k.value} (line #{k.start_line + 1}, first at line #{seen[k.value] + 1})" if seen.key?(k.value)
      seen[k.value] ||= k.start_line
    end
  end
  (node.children || []).each { |c| repeated_keys(c, found) }
  found
end

def load_edges
  tree = YAML.parse_file(EDGES)
  dups = tree ? repeated_keys(tree) : []
  abort "#{EDGES}: repeated keys: #{dups.join(", ")}" unless dups.empty?
  y = YAML.safe_load_file(EDGES)
  abort "#{EDGES}: no `nodes` map" unless y.is_a?(Hash) && y["nodes"].is_a?(Hash)
  nodes = y["nodes"].transform_values do |e|
    role = e["role"]
    abort "#{EDGES}: unknown role #{role.inspect}" if role && !ROLES.include?(role)
    abort "#{EDGES}: unknown gate #{e["gate"].inspect}" if e["gate"] && !GATES.include?(e["gate"])
    abort "#{EDGES}: unknown up #{e["up"].inspect}" if e["up"] && !UPS.include?(e["up"])
    { role: role, gate: e["gate"], link: e["link"], up: e["up"],
      value: (e["value"] || []).map { |t| parse_field(t) },
      skip: (e["skip"] || []).map { |t| parse_field(t) } }
  end
  [nodes, y["childless"] || []]
end

# ---- the arms ----

# The arm of field `idx`: how many value positions precede it, a list's
# length counted at run time, from the chain's base arm when the node has one.
def slot_expr(fields, idx, chained)
  terms = chained ? ["base"] : []
  fixed = 0
  fields[0...idx].each_with_index do |f, i|
    f.mode == :one ? fixed += 1 : terms << "an#{i}"
  end
  terms << fixed.to_s if fixed > 0
  terms.empty? ? "0" : terms.join(" + ")
end

def gen_wrapper(name, e)
  f = e[:value].first
  abort "#{name}: a wrapper has exactly one value field" unless e[:value].size == 1
  out = +"  case NK_#{name}: {\n"
  out << "    if (!(w->shapes & VPS_#{e[:gate]})) break;\n" if e[:gate]
  if f.mode == :one
    out << "    cur->node = nt_ref(nt, cur->node, \"#{f.name}\");\n"
  else
    abort "#{name}: a wrapper takes the last element of a list" unless f.mode == :last
    out << "    int an = 0;\n"
    out << "    const int *av = nt_arr(nt, cur->node, \"#{f.name}\", &an);\n"
    out << "    cur->node = an > 0 ? av[an - 1] : -1;\n"
  end
  out << "    cur->link = 0;\n"
  out << "    return VPSTEP_PEEL;\n"
  out << "  }\n"
end

def gen_branch(name, e)
  fields = e[:value]
  out = +"  case NK_#{name}: {\n"
  out << "    if (!(w->shapes & VPS_#{e[:gate]})) break;\n" if e[:gate]
  out << "    int n = cur->node;\n"
  out << "    int #{e[:link] ? "base = cur->link ? cur->arm : 0, " : ""}d = cur->depth + 1;\n"
  fields.each_with_index do |f, i|
    next if f.mode == :one
    abort "#{name}: a branch walks every element of a list" unless %i[all arms].include?(f.mode)
    out << "    int an#{i} = 0;\n"
    out << "    const int *av#{i} = nt_arr(nt, n, \"#{f.name}\", &an#{i});\n"
  end
  # pushed last field first, so the first pops first: source order
  fields.each_with_index.reverse_each do |f, i|
    slot = slot_expr(fields, i, !e[:link].nil?)
    if f.mode == :one
      link = f.name == e[:link] ? 1 : 0
      if f.opt
        out << "    int #{f.name}_at = nt_ref(nt, n, \"#{f.name}\");\n"
        out << "    if (#{f.name}_at >= 0) vp_push(w, #{f.name}_at, n, #{slot}, d, #{link});\n"
      else
        out << "    vp_push(w, nt_ref(nt, n, \"#{f.name}\"), n, #{slot}, d, #{link});\n"
      end
    else
      elem = f.mode == :arms ? "nt_ref(nt, av#{i}[i], \"#{f.sub}\")" : "av#{i}[i]"
      out << "    for (int i = an#{i} - 1; i >= 0; i--) vp_push(w, #{elem}, n, #{slot == "0" ? "i" : "#{slot} + i"}, d, 0);\n"
    end
  end
  out << "    return VPSTEP_EXPANDED;\n"
  out << "  }\n"
end

def generate(nodes)
  out = +"/* Generated by tools/gen_value_edges.rb from tools/value_edges.yml; do not edit.\n"
  out << "   The arms of vp_step's switch (src/value_pos.c) for the nodes whose value\n"
  out << "   positions are a fixed list of fields: a `wrapper` is looked through, a\n"
  out << "   `branch` is a parent of its fields. A gate is the shape bit that has to be\n"
  out << "   on; with it off the node is a leaf (the break leaves the switch). */\n"
  nodes.sort_by { |name, _| name }.each do |name, e|
    case e[:role]
    when "wrapper" then out << gen_wrapper(name, e)
    when "branch" then out << gen_branch(name, e)
    end
  end
  out
end

# ---- the upward arms ----

# The same value fields read the other way: is `child` one of them? A wrapper
# answers VPE_WRAP, a branch VPE_BRANCH (a conditional crossed). A field
# `f.*.g` (the statements of each `when` clause of a case) tests the element,
# the clause, as the child: its `g` is a hand-written test in vp_up_hand,
# which --check demands.
def gen_up_arm(name, e)
  verdict = e[:role] == "wrapper" ? "VPE_WRAP" : "VPE_BRANCH"
  out = +"  case NK_#{name}: {\n"
  out << "    if (!(shapes & VPS_#{e[:gate]})) return VPE_NONE;\n" if e[:gate]
  e[:value].each_with_index do |f, i|
    case f.mode
    when :one
      out << "    if (child == nt_ref(nt, p, \"#{f.name}\")) return #{verdict};\n"
    when :last
      out << "    int an#{i} = 0;\n"
      out << "    const int *av#{i} = nt_arr(nt, p, \"#{f.name}\", &an#{i});\n"
      out << "    if (an#{i} > 0 && av#{i}[an#{i} - 1] == child) return #{verdict};\n"
    else
      out << "    int an#{i} = 0;\n"
      out << "    const int *av#{i} = nt_arr(nt, p, \"#{f.name}\", &an#{i});\n"
      out << "    for (int i = 0; i < an#{i}; i++) if (av#{i}[i] == child) return #{verdict};\n"
    end
  end
  out << "    return VPE_NONE;\n"
  out << "  }\n"
end

def generate_up(nodes)
  out = +"/* Generated by tools/gen_value_edges.rb from tools/value_edges.yml; do not edit.\n"
  out << "   The arms of vp_up_edge's switch (src/value_pos.c): the value fields of\n"
  out << "   vp_step's arms read the other way, is `child` one of them. A gate is the\n"
  out << "   shape bit that has to be on. */\n"
  nodes.sort_by { |name, _| name }.each do |name, e|
    out << gen_up_arm(name, e) if %w[wrapper branch].include?(e[:role])
  end
  out
end

# ---- the check against Prism ----

# The child fields of every node in config.yml: name => { list:, kinds: } (the
# kinds a field allows, error-recovery ones left out; empty for any node).
def prism_children(config)
  config["nodes"].to_h do |n|
    fields = (n["fields"] || []).filter_map do |f|
      next unless %w[node node? node[]].include?(f["type"])
      kinds = Array(f["kind"]).grep(String)
      [f["name"], { list: f["type"] == "node[]", kinds: kinds }]
    end
    [n["name"], fields.to_h]
  end
end

def check(nodes, childless)
  abort "#{CONFIG} is missing: run `make deps` (it fetches the pinned Prism gem)" unless File.exist?(CONFIG)
  prism = prism_children(YAML.load_file(CONFIG))
  errors = childless.tally.select { |_, n| n > 1 }.keys.map { |k| "#{k}: listed twice under `childless`" }
  prism.each do |kind, fields|
    if fields.empty?
      errors << "#{kind}: has no child field, but is not listed under `childless`" unless childless.include?(kind) || nodes.key?(kind)
      errors << "#{kind}: listed under `childless` and under `nodes`" if childless.include?(kind) && nodes.key?(kind)
      next
    end
    e = nodes[kind]
    unless e
      errors << "#{kind}: not annotated (child fields: #{fields.keys.join(", ")})"
      next
    end
    check_node(kind, e, fields, prism, errors)
  end
  nodes.each_key { |k| errors << "#{k}: annotated, but Prism has no such node" unless prism.key?(k) }
  childless.each do |k|
    errors << "#{k}: listed under `childless`, but Prism has no such node" unless prism.key?(k)
    errors << "#{k}: listed under `childless`, but has child fields #{prism[k].keys.join(", ")}" if prism[k] && !prism[k].empty?
  end
  errors
end

# C source without its comments: what the checks read, so that a rule written
# only in a comment does not count. String and char literals are preserved so
# `/*` or `//` inside a literal does not swallow code.
def strip_c_comments(path)
  src = File.exist?(path) ? File.read(path) : ""
  src.gsub(%r{"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|/\*.*?\*/|//[^\n]*}m) do |m|
    if m.start_with?("/*") then m.gsub(/[^\n]/, " ")
    elsif m.start_with?("//") then ""
    else m
    end
  end
end

def iterator_code
  strip_c_comments(ITERATOR)
end

# The text of function `name` in code, from its definition's first line to
# its closing brace ("" when there is none)
def function_code(code, name)
  at = code =~ /^[A-Za-z][^\n;(]*\b#{Regexp.escape(name)}\([^;{]*\)\s*\{/
  fin = at && code.index("\n}\n", at)
  at && fin ? code[at..fin] : ""
end

def up_hand_code(code)
  function_code(code, "vp_up_hand")
end

# Strip balanced outer parentheses from a C subexpression.
def strip_outer_parens(expr)
  s = expr.strip
  while s.start_with?("(") && s.end_with?(")")
    depth = 0
    wraps = true
    s.each_char.with_index do |ch, i|
      depth += 1 if ch == "("
      depth -= 1 if ch == ")"
      if depth == 0 && i < s.length - 1
        wraps = false
        break
      end
      return s if depth < 0
    end
    break unless wraps && depth == 0
    s = s[1..-2].strip
  end
  s
end

# Split a C expression on top-level `sep` (outside parentheses), preserving
# trailing empty fields. Returns nil when parentheses are unbalanced.
def split_top_level(expr, sep)
  parts = []
  depth = 0
  start = 0
  i = 0
  while i < expr.length
    ch = expr[i]
    if ch == "("
      depth += 1
    elsif ch == ")"
      depth -= 1
      return nil if depth < 0
    elsif depth == 0 && expr[i, sep.length] == sep
      parts << expr[start...i].strip
      i += sep.length
      start = i
      next
    end
    i += 1
  end
  return nil if depth != 0
  parts << expr[start..].strip
  parts
end

# Parse a bitwise-OR expression of `NTK_*` names (and optional `0`), rejecting
# any other operator, unbalanced parens, or empty operands. With
# `require_atomic: true`, rejects unparenthesized top-level `|` so C `&`/`|`
# precedence bugs (`t & A | B`, `#define M A | B`) fail closed.
def parse_ntk_or_expr(expr, require_atomic: false)
  raw_parts = split_top_level(expr.strip, "|")
  return nil if raw_parts.nil?
  return nil if require_atomic && raw_parts.size > 1
  s = strip_outer_parens(expr)
  return nil if s.empty?
  parts = split_top_level(s, "|")
  return nil if parts.nil?
  if parts.size > 1
    names = []
    parts.each do |part|
      sub = parse_ntk_or_expr(part)
      return nil if sub.nil?
      names.concat(sub)
    end
    return names
  end
  return [] if s == "0"
  return [s] if s.match?(/\ANTK_\w+\z/)
  nil
end

# Composite NTK_* #define macros in src/node_table.h, validated as atomic or
# parenthesized pure `|` combinations of NTK_* bits.
def trait_macro_defs(errors)
  unless File.exist?(NODE_TABLE_H)
    errors << "src/node_table.h is missing"
    return {}
  end
  code = strip_c_comments(NODE_TABLE_H).gsub(/\\\r?\n/, " ")
  defs = {}
  code.scan(/^\s*#\s*define\s+(NTK_\w+)\s+([^\n]+)/) do |name, rhs|
    errors << "src/node_table.h repeats #define #{name}" if defs.key?(name)
    parsed = parse_ntk_or_expr(rhs, require_atomic: true)
    if parsed.nil? || parsed.empty?
      errors << "src/node_table.h: #define #{name} is not a parenthesized `|` of NTK_* bits: #{rhs.strip}"
    else
      defs[name] = parsed
    end
  end
  defs
end

def expand_trait_bits(names, defs, seen = {})
  bits = []
  names.each do |name|
    next if seen[name]
    seen[name] = true
    if defs.key?(name)
      bits.concat(expand_trait_bits(defs[name], defs, seen))
    else
      bits << name
    end
  end
  bits.uniq
end

# Parse `nt_nk_traits` in src/node_table.c into `{ kind => [leaf NTK_* bits] }`.
def load_nk_traits(defs, errors)
  unless File.exist?(NODE_TABLE_C)
    errors << "src/node_table.c is missing"
    return nil
  end
  nt_code = strip_c_comments(NODE_TABLE_C)
  m = nt_code.match(/\bnt_nk_traits\s*\[[^\]]*\]\s*=\s*\{(.*?)\}\s*;/m)
  unless m
    errors << "src/node_table.c has no nt_nk_traits table"
    return nil
  end
  body = m[1]
  if body.include?("#")
    errors << "src/node_table.c: preprocessor directive inside nt_nk_traits"
    return nil
  end
  table = {}
  body.split(",").each do |raw|
    entry = raw.strip
    next if entry.empty?
    em = entry.match(/\A\[\s*NK_(\w+)\s*\]\s*=\s*(.+)\z/m)
    unless em
      errors << "src/node_table.c: unrecognized nt_nk_traits entry: #{entry}"
      next
    end
    kind, expr = em[1], em[2]
    errors << "src/node_table.c repeats [NK_#{kind}] in nt_nk_traits" if table.key?(kind)
    parsed = parse_ntk_or_expr(expr)
    if parsed.nil?
      errors << "src/node_table.c: [NK_#{kind}] in nt_nk_traits is not a pure `|` of NTK_* bits: #{expr.strip}"
      next
    end
    table[kind] = expand_trait_bits(parsed, defs)
  end
  table
end

# The NodeKinds matched by vp_write_kind: fail-closed statement parser over
# `vp_write_kind(NodeKind <param>)` resolving its `NTK_*` masks against
# `nt_nk_traits` in src/node_table.c and its explicit `<param> == NK_<kind>`
# comparisons. Each `if (...) return VPW_PLAIN|VPW_LOGICAL;` arm is resolved
# independently so overlaps between plain and logical writes are caught.
def write_kinds_from_code(wk_text, errors)
  if wk_text.empty?
    errors << "src/value_pos.c has no vp_write_kind, which dispatches the write arms"
    return []
  end
  hm = wk_text.match(/\bvp_write_kind\s*\(\s*NodeKind\s+(\w+)\s*\)\s*\{(.*)\z/m)
  unless hm
    errors << "vp_write_kind has an unrecognized signature or body"
    return []
  end
  param, body = hm[1], hm[2]
  if body.include?("{") || body.include?("}")
    errors << "vp_write_kind must be flat `if (...) return VPW_*;` statements"
    return []
  end
  stmts = body.split(";").map(&:strip).reject(&:empty?)
  if stmts.empty? || stmts.last != "return VPW_NONE"
    errors << "vp_write_kind must end with `return VPW_NONE;`"
    return []
  end
  stmts = stmts[0..-2]
  trait_var = nil
  if stmts.first && (vm = stmts.first.match(/\A(?:const\s+)?uint32_t\s+(\w+)\s*=\s*nt_kind_traits\s*\(\s*#{Regexp.escape(param)}\s*\)\z/))
    trait_var = vm[1]
    stmts = stmts[1..]
  end
  defs = trait_macro_defs(errors)
  table = :unloaded
  kinds = []
  stmts.each do |stmt|
    im = stmt.match(/\Aif\s*\((.+)\)\s*return\s+(VPW_PLAIN|VPW_LOGICAL)\z/m)
    unless im
      errors << "vp_write_kind: unrecognized statement `#{stmt};`"
      next
    end
    cond = strip_outer_parens(im[1])
    disjuncts = split_top_level(cond, "||")
    if disjuncts.nil?
      errors << "vp_write_kind: unbalanced parentheses in `#{im[1].strip}`"
      next
    end
    disjuncts.each do |raw_disj|
      disj = strip_outer_parens(raw_disj)
      if (km = disj.match(/\A#{Regexp.escape(param)}\s*==\s*NK_(\w+)\z/) ||
               disj.match(/\ANK_(\w+)\s*==\s*#{Regexp.escape(param)}\z/))
        kinds << km[1]
      elsif (tm = disj.match(/\A(.+?)\s*&\s*(.+)\z/m)) &&
            (strip_outer_parens(tm[1]) == trait_var ||
             strip_outer_parens(tm[1]).match?(/\Ant_kind_traits\s*\(\s*#{Regexp.escape(param)}\s*\)\z/))
        parsed = parse_ntk_or_expr(tm[2], require_atomic: true)
        if parsed.nil? || parsed.empty?
          errors << "vp_write_kind: unrecognized trait mask `#{tm[2].strip}`"
          next
        end
        arm_bits = expand_trait_bits(parsed, defs)
        table = load_nk_traits(defs, errors) if table == :unloaded
        next unless table
        table.each { |kind, entry_bits| kinds << kind unless (entry_bits & arm_bits).empty? }
      else
        errors << "vp_write_kind: unrecognized condition term `#{disj}`"
      end
    end
  end
  kinds
end

def check_field(kind, f, shape, prism, errors)
  if shape.nil?
    errors << "#{kind}.#{f.name}: annotated, but Prism has no such child field"
  elsif shape[:list] && !f.list?
    errors << "#{kind}.#{f.name}: a list in Prism; spell it `#{f.name}.*` or `#{f.name}.last`"
  elsif !shape[:list] && f.list?
    errors << "#{kind}.#{f.name}: a single node in Prism, not a list"
  elsif f.mode == :arms
    hand = up_hand_code(iterator_code)
    shape[:kinds].each do |ek|
      errors << "#{kind}.#{f.name}.*.#{f.sub}: #{ek} has no child field #{f.sub}" unless prism[ek]&.key?(f.sub)
      # the generated upward arm of the parent tests the element itself (the
      # clause); the element's own field is read by a hand-written test there
      next if hand.include?("nt_kind(nt, p) == NK_#{ek} && child == nt_ref(nt, p, \"#{f.sub}\")")
      errors << "#{kind}.#{f.name}.*.#{f.sub}: the upward arm needs a hand-written test in vp_up_hand " \
                "(`nt_kind(nt, p) == NK_#{ek} && child == nt_ref(nt, p, \"#{f.sub}\")`)"
    end
  end
end

def check_node(kind, e, fields, prism, errors)
  seen = {}
  (e[:value] + e[:skip]).each do |f|
    errors << "#{kind}.#{f.name}: annotated twice" if seen[f.name]
    seen[f.name] = true
    check_field(kind, f, fields[f.name], prism, errors)
  end
  (fields.keys - seen.keys).each { |n| errors << "#{kind}.#{n}: child field not annotated" }
  errors << "#{kind}: `value` is empty but role is #{e[:role]}" if e[:role] && e[:value].empty?
  errors << "#{kind}: has value fields but no role" if e[:role].nil? && !e[:value].empty?
  return unless e[:link]
  errors << "#{kind}: link #{e[:link]} is not a value field" if e[:value].none? { |f| f.name == e[:link] }
  errors << "#{kind}: link #{e[:link]} does not allow #{kind} itself" unless fields.dig(e[:link], :kinds)&.include?(kind)
end

# A hand entry stands for an arm of the downward dispatch, and an arm there
# stands for a hand entry: `up: write` entries are matched by vp_write_kind
# through nt_nk_traits (src/node_table.c), and every other `hand` entry has a
# `case NK_<kind>:` label in vp_step. A hand arm for a kind the annotation
# generates would be a second label for it, and one for a kind the annotation
# does not call hand an arm nothing checks.
def check_hand(nodes)
  code = iterator_code
  errors = []
  step_text = function_code(code, "vp_step")
  errors << "src/value_pos.c has no vp_step, which dispatches the hand arms" if step_text.empty?
  step_labels = step_text.scan(/\bcase\s+NK_(\w+)\s*:/).flatten
  write_kinds = write_kinds_from_code(function_code(code, "vp_write_kind"), errors)
  # vp_up_hand reads the hand kinds the other way: its labels are checked
  # apart from the downward ones
  up_labels = up_hand_code(code).scan(/\bcase\s+NK_(\w+)\s*:/).flatten
  hand = nodes.select { |_, e| e[:role] == "hand" }.keys
  hand_writes = hand.select { |k| nodes[k][:up] == "write" }
  hand_step = hand - hand_writes
  (hand_step - step_labels).each { |k| errors << "#{k}: role `hand`, but vp_step has no `case NK_#{k}:`" }
  (step_labels - hand_step).each do |k|
    if hand_writes.include?(k)
      errors << "#{k}: marked `up: write`, but vp_step has a `case NK_#{k}:`"
    else
      role = nodes.dig(k, :role)
      errors << (role ? "#{k}: has a hand-written `case NK_#{k}:` but its role is `#{role}`" :
                        "#{k}: has a hand-written `case NK_#{k}:` but is not a `hand` entry")
    end
  end
  errors << "vp_step repeats a case label" if step_labels.size != step_labels.uniq.size
  (hand_writes - write_kinds).each { |k| errors << "#{k}: marked `up: write`, but vp_write_kind / nt_nk_traits does not match it" }
  (write_kinds - hand_writes).each do |k|
    role = nodes.dig(k, :role)
    errors << (role == "hand" ? "#{k}: matched by vp_write_kind / nt_nk_traits, but is not marked `up: write`" :
                                "#{k}: matched by vp_write_kind / nt_nk_traits, but is not a `hand` (`up: write`) entry")
  end
  errors << "vp_write_kind / nt_nk_traits matches a kind more than once" if write_kinds.size != write_kinds.uniq.size
  # the upward arms: one in vp_up_hand for each hand kind, except where the
  # annotation says the climb or the write rule reads it
  by_rule = hand.select { |k| nodes[k][:up] }
  (hand - by_rule - up_labels).each { |k| errors << "#{k}: role `hand`, but vp_up_hand has no `case NK_#{k}:` (or mark it `up: climb` or `up: write`)" }
  (up_labels & by_rule).each { |k| errors << "#{k}: marked `up: #{nodes[k][:up]}`, but vp_up_hand has a `case NK_#{k}:`" }
  (up_labels - hand).each { |k| errors << "#{k}: vp_up_hand has `case NK_#{k}:`, which is not a `hand` entry" }
  errors << "vp_up_hand repeats a case label" if up_labels.size != up_labels.uniq.size
  # fast-path switches in src/value_pos.c must stay in lockstep with value_edges.yml:
  # vp_is_active_kind lists every wrapper, branch, and non-write hand kind (plus vp_write_kind),
  # and vp_one's wrappers-only fast loop lists every ungated wrapper and up: climb jump kind.
  active_text = function_code(code, "vp_is_active_kind")
  if active_text.empty?
    errors << "src/value_pos.c has no vp_is_active_kind fast-path helper"
  else
    active_labels = active_text.scan(/\bcase\s+NK_(\w+)\s*:/).flatten
    active_expected = nodes.select { |_, e| e[:role] && e[:up] != "write" }.keys
    (active_expected - active_labels).each { |k| errors << "#{k}: active role `#{nodes[k][:role]}`, but vp_is_active_kind has no `case NK_#{k}:`" }
    (active_labels - active_expected).each { |k| errors << "#{k}: vp_is_active_kind has `case NK_#{k}:`, which is not a non-write active entry" }
    errors << "vp_is_active_kind repeats a case label" if active_labels.size != active_labels.uniq.size
    errors << "vp_is_active_kind must delegate VP_WRITES to vp_write_kind" unless active_text.include?("vp_write_kind(")
  end
  one_text = function_code(code, "vp_one")
  if one_text.empty?
    errors << "src/value_pos.c has no vp_one"
  else
    one_labels = one_text.scan(/\bcase\s+NK_(\w+)\s*:/).flatten
    one_expected = nodes.select { |_, e| (e[:role] == "wrapper" && e[:gate].nil?) || (e[:role] == "hand" && e[:up] == "climb") }.keys
    (one_expected - one_labels).each { |k| errors << "#{k}: ungated wrapper or jump, but vp_one fast path has no `case NK_#{k}:`" }
    (one_labels - one_expected).each { |k| errors << "#{k}: vp_one fast path has `case NK_#{k}:`, which is not an ungated wrapper or `up: climb` entry" }
    errors << "vp_one fast path repeats a case label" if one_labels.size != one_labels.uniq.size
    # vp_one's shapes == 0 loop assumes every branch and every non-write, non-climb
    # hand kind is gated by a VPS_* bit (so shapes == 0 leaves them as leaves).
    nodes.each do |k, e|
      if e[:role] == "branch" && e[:gate].nil?
        errors << "#{k}: role `branch` has no `gate:`, which vp_one's shapes == 0 fast path assumes"
      end
    end
    up_hand_text = up_hand_code(code)
    (hand - by_rule).each do |k|
      arm = up_hand_text[/\bcase\s+NK_#{Regexp.escape(k)}\s*:(.*?)(?=\bcase\s+NK_|\bdefault\s*:|\z)/m, 1]
      if arm.nil? || !arm.include?("shapes & VPS_")
        errors << "#{k}: role `hand` arm in vp_up_hand must gate on `shapes & VPS_` (assumed by vp_one's shapes == 0 fast path)"
      end
    end
  end
  errors
end

opts = {}
OptionParser.new do |p|
  p.on("--write") { opts[:write] = true }
  p.on("--check") { opts[:check] = true }
end.parse!

nodes, childless = load_edges
text = generate(nodes)
text_up = generate_up(nodes)

if opts[:check]
  errors = check(nodes, childless) + check_hand(nodes)
  errors << "src/value_pos_arms.inc is stale; regenerate with --write" unless File.exist?(OUTPUT) && File.read(OUTPUT) == text
  errors << "src/value_pos_edges.inc is stale; regenerate with --write" unless File.exist?(OUTPUT_UP) && File.read(OUTPUT_UP) == text_up
  if errors.empty?
    puts "value-edges-check: ok (#{nodes.size} annotated nodes, #{childless.size} childless)"
  else
    warn errors.map { |m| "value-edges-check: #{m}" }
    exit 1
  end
elsif opts[:write]
  File.write(OUTPUT, text)
  File.write(OUTPUT_UP, text_up)
  puts "wrote #{OUTPUT} and #{OUTPUT_UP}"
else
  print text
end
