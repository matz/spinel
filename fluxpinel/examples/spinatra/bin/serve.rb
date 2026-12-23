# bin/serve.rb -- the main of the classic style: loads the file of an app,
# then answers each request of a file, one for each line.
#
#   serve site.rb requests.txt
#
# The program reads the app at each run. A change of the app needs no
# build.

require_relative "../lib/spinatra/main"

load ARGV[0]

File.foreach(ARGV[1]) do |line|
  verb, path, query = line.split
  next if verb.nil? || path.nil?
  status, headers, body = Spinatra::Application.call(verb, path, query.to_s)
  shown = headers.map { |key, value| "#{key}=#{value}" }.join(" ")
  puts "#{verb} #{path} -> #{status} [#{shown}] #{body}"
end
