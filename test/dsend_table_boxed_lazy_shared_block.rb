# Dynamic send forwarding &block on a boxed receiver whose candidates include
# lazy and chain: dropping the ignored block on the lazy or chain arm leaves
# the shared BlockArgumentNode intact for the send and sibling arms.
class Target
  def ping(&blk)
    blk ? blk.call : :no_block
  end

  def pong
    block_given? ? yield : :no_block
  end
end

class Runner
  def initialize(name)
    @method_name = name
  end

  def make_lambda
    lambda do |target, &block|
      target.send(@method_name, &block)
    end
  end
end

objs = [Target.new, [1, 2]]
r_ping = Runner.new(ARGV[0] || :ping).make_lambda
r_pong = Runner.new(:pong).make_lambda
r_size = Runner.new(:size).make_lambda
r_lazy = Runner.new(:lazy).make_lambda
r_chain = Runner.new(:chain).make_lambda

puts r_ping.call(objs[0]) { :ok_ping }
puts r_ping.call(objs[0])
puts r_pong.call(objs[0]) { :ok_pong }
puts r_pong.call(objs[0])
puts r_size.call(objs[1])
puts(begin; r_lazy.call(objs[0]); rescue NoMethodError; :no_lazy; end)
puts(begin; r_chain.call(objs[0]); rescue NoMethodError; :no_chain; end)
