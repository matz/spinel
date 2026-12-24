class K2
  def tail = :tail
  private :tail if ARGV.empty?
  alias_method :tail2, :tail
end
p((K2.new.tail2 rescue :private))
p K2.private_instance_methods(false).sort
