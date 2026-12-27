# ripper.rb -- run each program of a directory under CRuby, with its own
# Ripper, and under Fluxpinel, with lib/ripper.rb over the prism of
# deps/libs, and compare what the two print.
#
# Usage: ruby test/ripper.rb FLUXPINEL DIR

require "open3"

fluxpinel, dir = ARGV
abort "usage: ruby test/ripper.rb FLUXPINEL DIR" unless dir
files = Dir[File.join(dir, "*.rb")].sort
failed = files.reject do |file|
  want, = Open3.capture2e("ruby", "-W0", file)
  got, = Open3.capture2e(File.expand_path(fluxpinel), file)
  next true if want == got

  line = want.lines.zip(got.lines).index { |a, b| a != b } || want.lines.size
  puts "FAIL #{file}: line #{line + 1}", "  CRuby:     #{want.lines[line]}", "  Fluxpinel: #{got.lines[line]}"
end
puts "ripper: #{files.size - failed.size}/#{files.size}"
exit failed.empty?
