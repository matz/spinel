# Writes N requests (default 200000) for bin/blog.rb to stdout: the lines of
# requests.txt, again and again.
#
#   ruby examples/spinatra/gen.rb 200000 > many.txt

n = (ARGV[0] || 200_000).to_i
lines = File.readlines(File.join(__dir__, "requests.txt"))
n.times { |i| print lines[i % lines.size] }
