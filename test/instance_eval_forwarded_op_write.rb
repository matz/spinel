# `@x ||= v`, `@x += v` and `@x &&= v` in a block a method forwards to
# instance_eval, on a class and on an object (Active Support's
# Ractors.on_main shape); one forwarder takes classes, another objects
module Ractors
  def self.on_main(obj = nil, &block)
    obj.instance_eval(&block)
  end
end

module Runner
  def self.run(obj, &block)
    obj.instance_eval(&block)
  end
end

class Post
  def self.partial_path
    @partial_path || Ractors.on_main(self) do
      @partial_path ||= "posts/post"
    end
  end

  def self.bump
    Ractors.on_main(self) do
      @count ||= 0
      @count += 2
      @count &&= @count * 10
    end
  end
end

class Counter
  attr_reader :n

  def tick
    Runner.run(self) { @n ||= 0; @n += 1 }
  end
end

p Post.partial_path, Post.partial_path
p Post.bump, Post.bump
c = Counter.new
c.tick
p c.tick, c.n
