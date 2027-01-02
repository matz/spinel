class Skipped
  def other = :new
  def self.choose
    puts :predicate
    alias_method :pick, :other
    !ARGV.empty?
  end

  def original = :old
  alias pick original
  alias saved pick if choose
end

p Skipped.new.pick, Skipped.method_defined?(:saved)
