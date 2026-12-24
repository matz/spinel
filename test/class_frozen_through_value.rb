# A class frozen through a value that may hold it (`[Post, 1][0].freeze`,
# a block's answer) refuses later writes of its class-level state, as one
# frozen through its constant does.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
class Post
  @@n = 0
  def self.path = @path || 1
  def self.bump = @@n += 1
  class << self
    attr_accessor :label
  end
end
Post.label = :a
y(Post) { |v| v }.freeze
p Post.frozen?
begin
  Post.instance_eval { @count = 9 }
  puts "set"
rescue => e
  p e.class
end
begin
  Post.label = :b
rescue => e
  p e.class
end
p Post.label
class Note
  def self.mark = @mark = 1
end
k = [Note, 1][0]
k.freeze
begin
  Note.mark
rescue FrozenError => e
  p e.message
end
p [1, 2].freeze.frozen?
