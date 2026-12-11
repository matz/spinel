# A block_given? the program defines through alias_method is called from a
# lambda literal too, as it is outside one.
class K
  def custom = :aliased
  alias_method :block_given?, :custom

  def run
    -> { block_given? }.call
  end
end
p K.new.run
