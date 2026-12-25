# clone and dup of a class or a module whose method_added is run for each
# method of the copy, and of a class for each singleton method too. The
# order among the methods is not CRuby's, so the names are sorted.
class Actions
  class << self
    attr_accessor :kept

    def added = @added ||= []

    def method_added(name)
      super
      added << [name, name.to_s.size]
    end
  end
end
class Pages < Actions
  @kept = [1]
  def index = :index
  def show = :show
  private def hidden = :hidden
  attr_reader :title
  def self.build = new
end
Pages.added.clear
[Pages.clone, Pages.dup].each do |c|
  p c.kept, c.added.equal?(Pages.added), c.name, c.superclass
  p c.build.index, c.new.show, c.new.respond_to?(:hidden)
  c.class_eval { def extra = 1 }
  p c.new.extra, Pages.method_defined?(:extra)
end
p Pages.added.map(&:first).sort

class Counted
  @seen = []
  def self.method_added(name) = ((@seen ||= []) << name)
  def self.seen = @seen
  def one = 1
  def two = 2
  undef two
end
p Counted.clone.seen.sort, Counted.seen.sort
module Noted
  def self.method_added(name) = ($noted << name)
  def self.single = 1
  $noted = []
  def a = 1
  def b = 2
end
$noted.clear
Noted.clone
p $noted.sort
