# An instance variable written in a block that instance_eval or instance_exec
# runs on a class or module named by a constant is that class's own.
module Ractors
  def self.on_main(obj, &block)
    obj.instance_eval(&block)
  end
end

class Post
  @count = 1

  def self.partial_path
    @partial_path || Ractors.on_main(self) do
      @partial_path ||= "posts/post"
    end
  end

  def self.state = [@partial_path, @count]
end

class Draft < Post; end

module Registry
  def self.entries = @entries
end

class Other
  def initialize
    @name = "other"
  end

  def rename
    [Post.instance_eval { @partial_path = to_s }, @name]
  end
end

p Post.partial_path
p Post.instance_eval { @partial_path = "a/b" }
Post.instance_eval do
  @count += 4
  @partial_path &&= @partial_path + "/c"
end
p Post.state
p Post.instance_eval { @extra = 3 }, Post.instance_variable_get(:@extra)

Draft.instance_eval { @count = 2 }
p Draft.state, Post.state

Registry.instance_eval { @entries = [:a] }
Registry.instance_eval { @entries << :b }
p Registry.entries

[1, 2].each { |i| Post.instance_exec(i) { |n| @count += n } }
p Post.state

p Other.new.rename

def leave
  Post.instance_eval do
    @count = 0
    return 2
  end
  3
end
p leave, Post.state

Post.freeze
begin
  Post.instance_eval { @count = 9 }
rescue => e
  p e.class
end
p Post.state
