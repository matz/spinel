# build2 escapes the components build refuses and tries again, and build
# refuses a nil in place of its components.
require "uri"
p URI::Generic.build2(scheme: "http", host: "h", path: "/a b").to_s
p URI::HTTP.build2(host: "h", path: "/é", query: "q=1").to_s
p URI::HTTP.build2(host: "h", path: "/plain").to_s
p URI::HTTP.build2([nil, "h", nil, "/a b", nil, nil]).to_s
begin
  URI::HTTP.build(host: "h", path: "/a b")
rescue URI::InvalidComponentError => e
  puts e.message
end
[URI::HTTP, URI::Generic].each do |k|
  begin
    p k.build(nil)
  rescue ArgumentError => e
    puts e.class
  end
end
begin
  p URI::HTTP.build({}).to_s
end
