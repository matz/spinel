class CustomError < StandardError
  def self.new(*args) = super("new")
  def initialize(message = "default")
    super("init: #{message}")
  end
end

def caught
  yield
rescue StandardError => e
  p [e.class, e.message]
end

p CustomError.new("x").message
caught { raise CustomError, "x" }
caught { raise CustomError }
class CustomError
  def self.exception(message = "default") = ArgumentError.new(message)
end
caught { raise CustomError, "custom" }
class ChildError < CustomError
end
caught { raise ChildError, "inherited" }
