class Base
  def self.name_part
  end
  def self.wrap
    "[" + name_part + "]"
  end
  def self.all = wrap
end
class Article < Base
  def self.name_part = "articles"
end
puts Article.all

class Page < Base
  def self.name_part = "pages"
end
puts Page.wrap
begin
  puts Base.all
rescue TypeError => e
  p [e.class, e.message]
end
