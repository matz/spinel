class Snapshot
  def first = 1
  def last = 2
  public :first
  alias current first if ARGV.empty?
  alias saved current
  alias current last if ARGV.empty?
end
p Snapshot.new.saved, Snapshot.new.current

class Hidden
  def first = 1
  def last = 2
  private :first, :last
  alias current first if ARGV.empty?
  alias saved current
  alias current last if ARGV.empty?
end
p Hidden.new.send(:saved), Hidden.new.send(:current)
p Hidden.private_method_defined?(:current)
p Hidden.private_method_defined?(:saved)

begin
  class Skipped
    def original = 3
    private :original
    alias current original unless ARGV.empty?
    alias saved current
  end
rescue NameError => e
  p e.class
end
