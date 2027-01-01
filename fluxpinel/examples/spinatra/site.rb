# site.rb -- an app in the classic style. bin/serve.rb loads it.

class Forbidden < StandardError; end

POSTS = { "1" => "Hello", "2" => "Spinel", "3" => "Fluxpinel" }

set :title, "My Blog"
set :per_page, 2
set :admin_key, "secret"
enable :footer

# the methods that each block of the app calls
module Format
  def post_line(id, title) = "post #{id}: #{title}"
  def counted(text) = "#{text} (#{POSTS.size} in all)"
end

helpers Format

helpers do
  def shout(text) = text.upcase
end

before { content_type "text/plain" }

before("/admin/*") do
  raise Forbidden, "no key" unless params["key"] == settings.admin_key
end

after { headers["x-posts"] = POSTS.size.to_s }

get("/") do
  shown = POSTS.keys.first(settings.per_page).join(" ")
  text = "#{settings.title}: posts #{shown}"
  settings.footer? ? counted(text) : text
end

get("/posts/:id") do
  pass if params["id"] == "new"
  title = POSTS[params["id"]]
  halt 404, "no post #{params["id"]}" unless title
  post_line(params["id"], title)
end

get("/posts/new") { "a form for a new post" }

post("/posts/:id") do
  status 201
  "made post #{params["id"]} with #{params["title"]}"
end

# the value is the status, the headers and the body
put("/posts/:id") { [202, { "x-post" => params["id"] }, "kept post #{params["id"]}"] }

# the body is views/page.erb in views/layout.erb
get("/pages/:id") do
  title = POSTS[params["id"]]
  halt 404, "no page #{params["id"]}" unless title
  content_type "text/html"
  @id = params["id"]
  erb :page, locals: { title: title, tags: %w[ruby spinel] }
end

get("/old/:id") { redirect "/posts/#{params[:id]}" }

get("/admin/stats") { "#{POSTS.size} posts of #{settings.title}" }

get("/boom") { Integer("x") }

get("/stop") { halt "stopped" }

not_found { "#{settings.title} has no page #{request_path}" }

error(Forbidden) { |e| halt 403, "forbidden: #{e.message}" }
error(ArgumentError) { |e| "bad argument: #{e.class}" }
