# A class method named like a Regexp method (options, source), called on a
# value that may be a Class while another class of the program defines an
# instance method of that name, runs the class method.
class Arguable
  def options
    []
  end

  def source
    "arguable"
  end
end

class Encode
  class << self
    def options
      [:format]
    end

    def source
      "encode"
    end
  end
end

name = ARGV.fetch(0, "encode")
target = name == "encode" ? Encode : Encode.new
command_class = target.is_a?(Class) ? target : target.class
p command_class.options
p command_class.source
