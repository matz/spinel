# bin/blog_server.rb -- the main of a server: answers HTTP requests with
# the app of blog.rb.
#
#   PORT=9292 blog_server
#
# Ctrl-C stops the server.

require_relative "../blog"
require_relative "../lib/spinatra/webrick"

server = Spinatra.server(Site, Integer(ENV.fetch("PORT", "9292")))
trap("INT") { server.shutdown }
trap("TERM") { server.shutdown }
server.start
