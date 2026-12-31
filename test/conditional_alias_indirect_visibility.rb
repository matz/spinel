class Reader
  def self.show(name) = public(name)
  def read = 1
  private :read
  show :read
  alias saved read if ARGV.empty?
end
p Reader.new.saved

class Reopened
  private def read = 2
  public :read
  class ::Reopened
    private :read
  end
  alias captured read if ARGV.empty?
end
p Reopened.private_method_defined?(:captured)
p (Reopened.new.captured rescue :hidden)

class Unrelated
  def read = 3
  private :read
  class Other
    def read = 4
    public :read
  end
  attr_reader :token
  alias copied read if ARGV.empty?
end
p Unrelated.private_method_defined?(:copied)

class Nested
  private def read = 5
  public :read
  module Other
    class ::Nested
      private :read
    end
  end
  alias pinned read if ARGV.empty?
end
p Nested.private_method_defined?(:pinned)

class Outer
  def read = 6
  private :read
  module Other
    class Outer
      def read = 7
    end
  end
  alias kept read if ARGV.empty?
end
p Outer.private_method_defined?(:kept)
