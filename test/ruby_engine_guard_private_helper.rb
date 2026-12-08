# `private` with a helper method in a reopened String leaves String#==
# public: the guard is folded beside Object.include.
module Empty; end
Object.include(Empty)
class String
  private
  def helper = 1
  public
  private def helper2 = 2
  private :helper
end
class Time
  class << self
    if RUBY_ENGINE == "ruby"
      def at_with_coercion(*args) = at_without_coercion(*args)
      alias_method :at_without_coercion, :at
      alias_method :at, :at_with_coercion
    end
  end
end
p Time.at(0).utc.year
