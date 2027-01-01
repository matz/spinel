# An inherited the program gives StandardError answers for each class the loop makes below it.
class StandardError
  def self.inherited(k) = puts("se")
end
module St
  class Status < StandardError
    class << self
      attr_reader :code
    end

  end
  class Info < Status; end
  class Error < Status; end
  Messages = { 100 => "Continue", 404 => "Not Found" }
  Map = {}
  Messages.each { |code, message|
    err_name = message.gsub(/[ \-]/, "")
    case code
    when 100...200 then parent = Info
    when 400...500 then parent = Error
    end
    err_class = Class.new(parent)
    err_class.instance_variable_set(:@code, code)
    const_set(err_name, err_class)
    Map[code] = err_class
  }
  def self.[](code) = Map[code]
end
p St::NotFound.code, St[404], St[100] == St[404], St[404].superclass
