# builtin_census.rb -- count the builtin methods Fluxpinel writes by hand
# against the wrappers it generates from spinel, and fail on a shadow.
#
# Usage: ruby tools/builtin_census.rb MANIFEST [SHADOWED]
#
# MANIFEST is the manifest.tsv of bop_gen. SHADOWED is the shadowed.txt that
# tools/oracle.rb writes from a run of the corpus: each line a call that a
# hand-written method answered while a generated wrapper fits it. The
# builtin layer of Fluxpinel stands in for what spinel lacks (docs/design.md,
# section 3.2.2), so such a method is a second implementation and goes.
# tools/shadowed_known.txt lists the shadows that are known: a method, then
# a tab and a reason when the method stays (what the row lacks for the
# walker), or no reason when the method is to remove. The script prints
# one line of counts and the shadows, and exits 1 on a shadow that the list
# does not name. A listed shadow that the run did not find is a line to
# remove.
#
# The script also reads bop_off.tsv beside MANIFEST: the wrappers that do
# not compile or link, which the build turns off. It exits 1 on a wrapper
# that tools/bop_off_known.txt does not name.

manifest, shadowed = ARGV
abort "usage: builtin_census.rb MANIFEST [SHADOWED]" unless manifest
known = {}
File.readlines(File.join(__dir__, "shadowed_known.txt"), chomp: true).each do |l|
  next if l.empty? || l.start_with?("#")
  m, why = l.split("\t", 2)
  known[m] = why.to_s
end

src = File.expand_path("../src", __dir__)
files = Dir.glob(File.join(src, "*.c"))
hand = files.sum { |f| File.read(f).scan(/FX_IS\("/).size }
hand_files = files.count { |f| File.read(f).include?('FX_IS("') }
prelude = File.read(File.join(src, "prelude.rb")).scan(/^\s*def /).size
gen = File.readlines(manifest).count { |l| l.split("\t")[5] == "gen" }

lines = shadowed && File.exist?(shadowed) ? File.readlines(shadowed, chomp: true).reject(&:empty?) : []
found = lines.map { |l| l.split("\t").first }
new = lines.reject { |l| known.key?(l.split("\t").first) }
kept = found.count { |m| !known[m].to_s.empty? }
puts "census: hand-written FX_IS #{hand} in #{hand_files} files, prelude defs #{prelude}, " \
     "generated wrappers #{gen}, shadowed #{lines.size} (known #{lines.size - new.size}, new #{new.size}): " \
     "#{lines.size - new.size - kept} to remove, #{kept} kept with a reason"
new.each do |l|
  m, n, tests = l.split("\t")
  puts "census: new shadow #{m} (#{n} tests: #{tests}): remove the hand-written method, or list it in tools/shadowed_known.txt"
end
(known.keys - found).each { |m| puts "census: known shadow #{m} not found: remove its line from tools/shadowed_known.txt" } unless lines.empty?

# The wrappers that the build turned off (bop_off.tsv beside the manifest,
# from tools/bop_report.rb): a wrapper that tools/bop_off_known.txt does
# not name fails the census, as its method went away with no notice.
off_known = {}
File.readlines(File.join(__dir__, "bop_off_known.txt"), chomp: true).each do |l|
  next if l.empty? || l.start_with?("#")
  w, why = l.split("\t", 2)
  off_known[w] = why.to_s
end
off_file = File.join(File.dirname(manifest), "bop_off.tsv")
new_off = []
if File.exist?(off_file)
  off = File.readlines(off_file, chomp: true).reject(&:empty?).map { |l| l.split("\t", 4) }
  new_off = off.reject { |w,| off_known.key?(w) }
  puts "census: wrappers off #{off.size} (known #{off.size - new_off.size}, new #{new_off.size})"
  new_off.each do |w, _id, step, err|
    puts "census: new wrapper off #{w}: it does not #{step} (#{err})"
    puts "census:   make tools/bop_gen.c fit the row, or list #{w} in tools/bop_off_known.txt with a reason"
  end
  (off_known.keys - off.map(&:first)).each do |w|
    puts "census: known wrapper #{w} is on again: remove its line from tools/bop_off_known.txt"
  end
end
exit(new.empty? && new_off.empty? ? 0 : 1)
