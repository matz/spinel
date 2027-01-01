# blog.rb -- an app of Spinatra: the posts of a blog, in memory.

require_relative "lib/spinatra"

class Forbidden < StandardError; end

class Blog < Spinatra::Base
  POSTS = { "1" => "Hello", "2" => "Spinel", "3" => "Fluxpinel" }

  before { content_type "text/plain" }

  before("/admin/*") do
    raise Forbidden, "no key" unless params["key"] == "secret"
  end

  after { headers "x-posts" => POSTS.size.to_s }

  helpers do
    def post_ids = POSTS.keys.join(" ")
  end

  get("/") { "posts: #{post_ids}" }

  get("/posts/:id") do
    pass if params["id"] == "new"
    title = POSTS[params["id"]]
    halt 404, "no post #{params["id"]}" unless title
    "post #{params["id"]}: #{title}"
  end

  get("/posts/new") { "a form for a new post" }

  post("/posts/:id") do
    status 201
    "made post #{params["id"]} with #{params["title"]}"
  end

  # the value is the status, the headers and the body
  put("/posts/:id") { [202, { "x-post" => params["id"] }, "kept post #{params["id"]}"] }

  post("/notes") do
    text = request.body.read
    "a note of #{text.bytesize} bytes (#{request.content_type})"
  end

  get("/old/:id") { redirect "/posts/#{params[:id]}" }

  get("/admin/stats") { "#{POSTS.size} posts" }

  get("/boom") { Integer("x") }

  get("/stop") { halt "stopped" }

  not_found { "no page #{request_path}" }

  error(Forbidden) { |e| halt 403, "forbidden: #{e.message}" }
  error(ArgumentError) { |e| "bad argument: #{e.class}" }
end

# An app on top of the blog: it has the routes, the filters and the
# handlers of Blog too.
class Site < Blog
  before { headers "x-site" => "1" }

  get("/about") { "about the site" }
end
