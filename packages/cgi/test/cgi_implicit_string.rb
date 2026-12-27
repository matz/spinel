# Each escape and unescape converts its argument as CRuby's implicit
# conversion does: through #to_str, and with a TypeError for anything else.
require "cgi"
class Title
  def initialize(s) = @s = s
  def to_str = @s
end
class Hidden
  private def to_str = "a&b c"
end
class Wrong
  def to_str = 5
end
def try
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
calls = {
  escape: ->(x) { CGI.escape(x) },
  escapeURIComponent: ->(x) { CGI.escapeURIComponent(x) },
  escapeHTML: ->(x) { CGI.escapeHTML(x) },
  unescapeHTML: ->(x) { CGI.unescapeHTML(x) },
  unescape: ->(x) { CGI.unescape(x) },
}
calls.each do |name, call|
  puts name
  [Title.new("a &lt;b"), Hidden.new, Wrong.new, nil, 5, :sym, true, ["a"]].each { |x| try { call.call(x) } }
end
try { CGI.escape("a b") }
try { CGI.escape(nil) }
