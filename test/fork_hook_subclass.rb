module Process
  def self._fork = 47
end

class ForkBase
  def call = fork
  def explicit = Kernel.fork
  def with_block = fork { :yielded }
end
class OwnFork < ForkBase
  private def fork(&block)
    block ? block.call : :mine
  end
end
class InheritedFork < OwnFork
end

p ForkBase.new.call, OwnFork.new.call, InheritedFork.new.call
p OwnFork.new.explicit, ForkBase.new.with_block, OwnFork.new.with_block

begin
  public_send(:fork)
rescue NoMethodError
  puts :private_fork
end
p fork, Process.public_send(:fork)
