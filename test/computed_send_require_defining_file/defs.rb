class Todo
  def self.declare(name) = (@names ||= []) << "defs #{name}"
end
