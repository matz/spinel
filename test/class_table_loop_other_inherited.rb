# A module body's loop makes classes from a table beside classes whose inherited is no superclass's of theirs: CRuby asks
# only the superclass's chain, for a loop in this file or in one it loads, before or after the class with the hook.
require_relative "class_table_loop_other_inherited/status"
class Base
  def self.inherited(app)
    (@subs ||= []) << app.name
    super
  end
  def self.subs = @subs
end
class Site < Base; end
class Meta
  class << self
    def inherited(k) = (puts "meta"; super)
  end
end
class Meta2 < Meta; end
class Out; end
def Out.inherited(k) = puts("out")
class Out2 < Out; end
class Cond
  def self.inherited(k) = puts("cond") if ARGV.empty?
end
class Cond2 < Cond; end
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
p Loaded::Gone.code, Loaded[410], Loaded[101].superclass
p Base.subs
class Page < Base; end
p Base.subs
