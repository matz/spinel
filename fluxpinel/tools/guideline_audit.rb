# guideline_audit.rb -- find a change that does not keep a rule of
# docs/guidelines that a script can check.
#
# Usage: ruby guideline_audit.rb SPINEL
#
# SPINEL is the spinel checkout. The script reads the sources only, so it
# needs no build. It has two checks:
#
#   lib   A file of lib/ is in place of a file of a package of spinel
#         (docs/guidelines/libraries.md, rule 4). The name of lib/a/b.rb
#         is a/b. The loader finds lib/a/b.rb before the file
#         SPINEL/packages/a/a/b.rb, so that file of the package does not
#         load. The files of lib/fluxpinel/ are no such files: the loader
#         reads them after the package.
#
#   hook  A hook of the runtime that the compiled program sets too gets a
#         function of Fluxpinel, and Fluxpinel does not save the function
#         that was there before (docs/guidelines/runtime.md, rule 8).
#         - A hook is a variable sp_NAME_fn or sp_NAME_hook.
#         - Fluxpinel sets it with `sp_X = fx_Y;` or with
#           `SP_INSTALL_HOOK(sp_X, fx_Y)` in src/*.c.
#         - The compiled program sets it when a file of SPINEL/src has
#           the same assignment in the C text that it emits.
#         - Fluxpinel saves the earlier function when a file of src/ reads
#           the hook into a variable: `... = sp_X;`.
#
# tools/guideline_known.txt lists the findings that are known. The script
# prints each finding that the list does not have and each line of the
# list that has no finding, and exits 1 when there is one. A line with no
# finding thus does not stay in the list.
#
# The checks read the form of the code. Code in another form passes them,
# and the hook check does not see whether the hook calls the function
# that it saved. They find a change that does not know the rule, and
# nothing more.

spinel = ARGV[0] or abort "usage: ruby guideline_audit.rb SPINEL"
%w[packages src].each do |dir|
  abort "guideline_audit: #{spinel} has no directory #{dir}" unless File.directory?(File.join(spinel, dir))
end
root = File.expand_path("..", __dir__)
known_file = File.join(__dir__, "guideline_known.txt")

RULE = {
  "lib" => "docs/guidelines/libraries.md, rule 4",
  "hook" => "docs/guidelines/runtime.md, rule 8"
}.freeze

# check and target => the text of the finding
found = {}

# lib: the files of lib/ in place of a file of a package
lib = File.join(root, "lib")
Dir.glob("**/*.rb", base: lib).sort.each do |path|
  name = path.delete_suffix(".rb")
  top = name.split("/").first
  next if top == "fluxpinel"
  next unless File.file?(File.join(spinel, "packages", top, path))
  found["lib #{name}"] = "lib/#{path} is in place of packages/#{top}/#{path}"
end

# hook: the hooks that Fluxpinel sets, that the compiled program sets too,
# and whose earlier function Fluxpinel does not save
HOOK = /sp_\w+_(?:fn|hook)/
read = ->(f) { File.read(f, encoding: "UTF-8") }
src = Dir.glob(File.join(root, "src", "*.c")).sort.to_h { |f| [f, read.(f)] }
sets = {}
src.each do |file, text|
  text.each_line.with_index(1) do |line, no|
    hook = line[/\b(#{HOOK})\s*=\s*fx_\w+\s*;/, 1] || line[/\bSP_INSTALL_HOOK\(\s*(#{HOOK})\s*,\s*fx_\w+\s*\)/, 1]
    sets[hook] ||= "src/#{File.basename(file)}:#{no}" if hook
  end
end
emitted = Dir.glob(File.join(spinel, "src", "*.c")).map { |f| read.(f) }.join
all = src.values.join
sets.each do |hook, at|
  next unless emitted.match?(/\b#{hook}\s*=[^=]|\bSP_INSTALL_HOOK\(\s*#{hook}\s*,/)
  next if all.match?(/[^=!<>]=\s*#{hook}\s*;/)
  found["hook #{hook}"] = "#{at} sets #{hook} and does not save the function of the compiled program"
end

known = {}
File.readlines(known_file, chomp: true).each do |l|
  next if l.empty? || l.start_with?("#")
  key, why = l.split("\t", 2)
  known[key] = why.to_s
end

new = found.keys - known.keys
gone = known.keys - found.keys
kept = (found.keys & known.keys).count { |k| !known[k].empty? }
puts "guideline_audit: #{found.size} findings (known #{found.size - new.size}, new #{new.size}): " \
     "#{found.size - new.size - kept} with no reason, #{kept} kept with a reason"
new.each do |key|
  puts "guideline_audit: #{found[key]} (#{RULE[key.split.first]})"
  puts "  Correct it, or add the line `#{key}` and a tab and the reason to tools/guideline_known.txt."
end
gone.each { |key| puts "guideline_audit: known `#{key}` not found: remove its line from tools/guideline_known.txt" }
exit 1 unless new.empty? && gone.empty?
