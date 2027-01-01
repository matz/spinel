# The superclass of the classes the loop makes extends a module with an inherited, which CRuby calls for each.
module Hk
  def inherited(k) = (puts "hk"; super)
end
module St
  class Status < StandardError
    class << self
      attr_reader :code
    end
    extend Hk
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
