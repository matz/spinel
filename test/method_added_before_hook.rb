class Base
  def early = 0
  def self.method_added(n)
    (@log ||= []) << n
  end
  def self.log = @log
  def a = 1
  private def b = 2
  attr_reader :c
  define_method(:d) { 4 }
  alias_method :e, :a
end
p Base.log
