# bop_why.rb -- tell why Fluxpinel has, or does not have, a builtin method.
#
# Usage: ruby tools/bop_why.rb BUILD METHOD...
#
# METHOD is the name of a method ("b"), or the method as the trace of
# FX_TRACE_MISSING names it ("String#b/0", "Array.new/1"); the script
# reads the name from it. BUILD is the build directory: it holds
# manifest.tsv (from bop_gen) and bop_off.tsv (from tools/bop_report.rb).
#
# For each row of the builtin table of spinel with that name, the script
# prints the family and the variant of the receiver and the state of the
# generated wrapper:
#
#   wrapper ok    the wrapper answers the call
#   wrapper off   the wrapper does not compile or link, with the error
#   no wrapper    the generator cannot expand the row, or the row has no
#                 template, with the reason
#
# The script then names the hand-written methods of that name in src/.
# With no row and no hand-written method, Fluxpinel does not have the
# method.

build = ARGV.shift
abort "usage: bop_why.rb BUILD METHOD..." if build.nil? || ARGV.empty?
manifest = File.join(build, "manifest.tsv")
abort "bop_why: #{manifest} is missing: run make first" unless File.exist?(manifest)

rows = File.readlines(manifest, chomp: true).map { |l| l.split("\t", -1) }
off = {}
off_file = File.join(build, "bop_off.tsv")
if File.exist?(off_file)
  File.readlines(off_file, chomp: true).each do |l|
    _name, id, step, err = l.split("\t", 4)
    off[id] = "it does not #{step} (#{err})"
  end
end
src = File.expand_path("../src", __dir__)
sources = Dir.glob(File.join(src, "*.c")).sort.to_h { |f| [File.basename(f), File.read(f)] }
prelude = File.read(File.join(src, "prelude.rb"))

# "String#b/0" and "Array.new/1" to "b" and "new"; a bare name stays
def method_name(text)
  t = text.sub(%r{/\d+\z}, "")
  t =~ /\A[A-Za-z_][A-Za-z0-9_:]*[#.](.+)\z/ ? $1 : t
end

def state(status, id, reason, off)
  case status
  when "gen" then off[id] ? "wrapper off: #{off[id]}" : "wrapper ok"
  when "skip" then "no wrapper: the generator cannot expand the row (#{reason})"
  when "emitter" then "no wrapper: the codegen of spinel writes the row with an emitter of its own (#{reason})"
  else "no wrapper: the row only types the call, and the codegen of spinel writes it by hand"
  end
end

ARGV.map { |a| method_name(a) }.uniq.each do |name|
  found = rows.select { |r| r[3] == name }
  if found.empty?
    puts "#{name}: no row in the builtin table of spinel"
  else
    puts "#{name}: #{found.size == 1 ? '1 row' : "#{found.size} rows"} in the builtin table of spinel"
    found.each do |id, _row, recv, _name, variant, status, reason|
      puts format("  %-28s %s", "#{recv}/#{variant}", state(status, id, reason, off))
    end
  end
  hand = sources.map { |f, text| [f, text.scan("FX_IS(\"#{name}\")").size] }.reject { |_, n| n.zero? }
  hand << ["prelude.rb", 1] if prelude.match?(/^\s*def #{Regexp.escape(name)}\b/)
  if hand.empty?
    puts "  no hand-written method in src/"
  else
    puts "  hand-written in src/: #{hand.map { |f, n| "#{f} (#{n})" }.join(', ')}"
  end
end
