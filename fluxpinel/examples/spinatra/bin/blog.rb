# bin/blog.rb -- the main: answers each request of a file, one for each line.
#
#   GET /posts/7
#   POST /posts/9 title=Nine+%26+Ten%21
#
# It prints the status, the headers and the body of each answer.

require_relative "../blog"

File.foreach(ARGV[0]) do |line|
  verb, path, query = line.split
  next if verb.nil? || path.nil?
  status, headers, body = Site.call(verb, path, query.to_s)
  shown = headers.map { |key, value| "#{key}=#{value}" }.join(" ")
  puts "#{verb} #{path} -> #{status} [#{shown}] #{body}"
end
