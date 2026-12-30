#!/usr/bin/env ruby
# frozen_string_literal: true
# frontend_include_check.rb -- enforce the frontend <-> codegen header boundary (#20000).
#
#   tools/frontend_include_check.rb [--root DIR] [--staged | --rev REV] [--quiet]
#
# Enforces both directions of the header boundary under src/ (.c, .h, .inc):
#   - Non-codegen files must not include codegen headers (`codegen*.h`) unless
#     listed in tools/frontend_include.allow.
#   - Codegen files (`codegen*`) must not include `analyze_internal.h` unless
#     listed in tools/frontend_include.allow.
#
# Stale entries in tools/frontend_include.allow fail so the allowlist shrinks
# monotonically as #20000 severs remaining reverse edges.
#
# With --staged the sources and allowlist are read from the git index; with
# --rev REV from that revision (matching tools/arch_kpi_check.rb and
# tools/node_fields_check.rb). Exit status: 0 clean, 1 on any violation.
require "open3"
require "strscan"

ROOT = File.expand_path("..", __dir__)
ALLOW_PATH = "tools/frontend_include.allow"
SRC_PATH_RX = %r{\Asrc/(?:[^/]+/)*[^/]+\.(?:c|h|inc)\z}
GIT_ENV = {
  "GIT_DIR" => nil,
  "GIT_WORK_TREE" => nil,
  "GIT_COMMON_DIR" => nil,
  "GIT_INDEX_FILE" => nil,
  "GIT_OBJECT_DIRECTORY" => nil,
  "GIT_ALTERNATE_OBJECT_DIRECTORIES" => nil,
}.freeze

root = ROOT
mode = nil
rev = nil
quiet = false

i = 0
while i < ARGV.size
  case ARGV[i]
  when "--root"
    i += 1
    root = ARGV[i]
    abort "frontend-include-check: --root needs a directory" if root.nil? || root.empty?
  when "--staged"
    abort "usage: frontend_include_check.rb [--root DIR] [--staged | --rev REV] [--quiet]" if mode
    mode = "--staged"
  when "--rev"
    abort "usage: frontend_include_check.rb [--root DIR] [--staged | --rev REV] [--quiet]" if mode
    mode = "--rev"
    i += 1
    rev = ARGV[i]
    abort "frontend-include-check: --rev needs a revision" if rev.nil? || rev.empty?
  when "--quiet"
    quiet = true
  else
    abort "usage: frontend_include_check.rb [--root DIR] [--staged | --rev REV] [--quiet]"
  end
  i += 1
end

def git_show(root, spec)
  out, st = Open3.capture2(GIT_ENV, "git", "-C", root, "show", spec, binmode: true)
  st.success? ? out : nil
end

def read_tree(root, mode, rev)
  files = {}
  case mode
  when "--staged", "--rev"
    ref = mode == "--staged" ? ":" : "#{rev}:"
    list = mode == "--staged" ? ["ls-files", "-z", "--", "src"] : ["ls-tree", "-z", "-r", "--name-only", rev, "--", "src"]
    names, st = Open3.capture2(GIT_ENV, "git", "-C", root, *list, binmode: true)
    abort "frontend-include-check: git #{list.first} failed" unless st.success?
    names.b.split("\0").grep(SRC_PATH_RX).sort.each do |f|
      files[f] = git_show(root, "#{ref}#{f}") or abort "frontend-include-check: cannot read #{ref}#{f}"
    end
    allow = git_show(root, "#{ref}#{ALLOW_PATH}")
  else
    src_root = File.join(root, "src")
    if File.directory?(src_root)
      Dir.glob("**/*.{c,h,inc}", File::FNM_DOTMATCH, base: src_root).sort.each do |rel|
        full = File.join(src_root, rel)
        next unless File.file?(full)
        files["src/#{rel}".b] = File.binread(full)
      end
    end
    ap = File.join(root, ALLOW_PATH)
    allow = File.exist?(ap) ? File.binread(ap) : nil
  end
  [files, allow]
end

# C Translation Phase 2 (backslash-newline line splicing) + Phase 3 (replacing
# /* ... */ and // comments with spaces while preserving string/char literals),
# yielding each logical line with the 1-based physical line number of its first
# non-whitespace token.
def each_logical_line(src)
  norm = src.b.gsub("\r\n", "\n")
  spliced = String.new(encoding: Encoding::BINARY, capacity: norm.bytesize)
  splices = []
  pos = 0
  while (idx = norm.index("\\\n", pos))
    spliced << norm.byteslice(pos, idx - pos)
    splices << spliced.bytesize
    pos = idx + 2
  end
  spliced << norm.byteslice(pos, norm.bytesize - pos)

  sc = StringScanner.new(spliced)
  phys_line = 1
  si = 0
  cur = String.new(encoding: Encoding::BINARY)
  first_tok_line = nil

  advance_splices = lambda do |byte_pos|
    while si < splices.size && splices[si] <= byte_pos
      phys_line += 1
      si += 1
    end
  end

  until sc.eos?
    advance_splices.call(sc.pos)
    if sc.scan(/\n/)
      yield cur, (first_tok_line || phys_line) unless cur.empty?
      cur.clear
      first_tok_line = nil
      phys_line += 1
    elsif (ws = sc.scan(/[ \t\f\v]+/))
      cur << ws
    elsif cur.match?(INCLUDE_HDR_PREFIX_RX) && (tok = sc.scan(/<[^>\n]+>/))
      first_tok_line ||= phys_line
      cur << tok
    elsif (tok = sc.scan(%r{/\*[^*]*\*+(?:[^/*][^*]*\*+)*/|/\*[\s\S]*\z}))
      cur << " "
      phys_line += tok.count("\n")
    elsif sc.scan(%r{//[^\n]*})
      cur << " "
    elsif (tok = sc.scan(/"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'/))
      first_tok_line ||= phys_line
      cur << tok
    elsif (tok = sc.scan(/[^ \t\f\v\n"'\/<]+/))
      first_tok_line ||= phys_line
      cur << tok
    else
      first_tok_line ||= phys_line
      cur << sc.getch
    end
  end
  yield cur, (first_tok_line || phys_line) unless cur.empty?
end

INCLUDE_HDR_PREFIX_RX = /\A[ \t\f\v]*#[ \t\f\v]*include[ \t\f\v]*\z/
CODEGEN_INC_RX = /\A\s*#\s*include\s*["<]((?:[^">]*\/)?codegen[^">\/]*\.h)[">]/
ANALYZE_INT_RX = /\A\s*#\s*include\s*["<]((?:[^">]*\/)?analyze_internal\.h)[">]/
ALLOWED_HDR_RX = /\A(?:codegen[^\/]*\.h|analyze_internal\.h)\z/

files, allow_text = read_tree(root, mode, rev)
abort "frontend-include-check: missing #{ALLOW_PATH}" unless allow_text

allowed = {}
errors = []

allow_text.each_line.with_index(1) do |line, lineno|
  l = line.sub(/#.*/, "").strip
  next if l.empty?
  parts = l.split(/\s+/, 3)
  bad_rel = parts[0].nil? || parts[0] !~ SRC_PATH_RX || parts[0].split("/").any? { |s| s == "." || s == ".." }
  if parts.size < 3 || bad_rel || parts[1] !~ ALLOWED_HDR_RX
    errors << "#{ALLOW_PATH}:#{lineno}: malformed entry (expected '<src/file> <codegen*.h|analyze_internal.h> <reason>'): #{line.strip}"
    next
  end
  is_cg = File.basename(parts[0]).start_with?("codegen")
  if is_cg && parts[1] != "analyze_internal.h"
    errors << "#{ALLOW_PATH}:#{lineno}: codegen file entry must name analyze_internal.h: #{line.strip}"
    next
  elsif !is_cg && parts[1] == "analyze_internal.h"
    errors << "#{ALLOW_PATH}:#{lineno}: non-codegen file entry must name a codegen*.h header: #{line.strip}"
    next
  end
  key = [parts[0], parts[1]]
  if allowed.key?(key)
    errors << "#{ALLOW_PATH}:#{lineno}: duplicate entry for #{parts[0]} -> #{parts[1]}"
  else
    allowed[key] = parts[2]
  end
end

seen = {}

files.each do |path, src|
  is_cg = File.basename(path).start_with?("codegen")
  rx = is_cg ? ANALYZE_INT_RX : CODEGEN_INC_RX
  each_logical_line(src) do |line, lineno|
    next unless (m = rx.match(line))
    hdr = File.basename(m[1])
    key = [path, hdr]
    seen[key] ||= lineno
  end
end

seen.keys.sort.each do |key|
  next if allowed.key?(key)
  path, hdr = key
  if File.basename(path).start_with?("codegen")
    errors << "#{path}:#{seen[key]}: codegen file includes #{hdr} (move needed public query to analyze.h / frontend; see #20000 and docs/internals/architecture.md)"
  else
    errors << "#{path}:#{seen[key]}: non-codegen file includes #{hdr} (move shared query/type to frontend; see #20000 and docs/internals/architecture.md)"
  end
end

allowed.keys.sort.each do |key|
  next if seen.key?(key)
  path, hdr = key
  errors << "#{ALLOW_PATH}: stale entry #{path} #{hdr} (remove now that this include edge is gone)"
end

if errors.empty?
  puts "frontend-include-check: pass (#{seen.size} tracked edge#{'s' unless seen.size == 1} across #{seen.keys.map(&:first).uniq.size} files)" unless quiet
  exit 0
else
  errors.each { |e| warn "frontend-include-check: FAIL #{e}" }
  exit 1
end
