module Loaded
  class Status < StandardError
    class << self
      attr_reader :code
    end

  end
  class Info < Status; end
  class Error < Status; end
  Names = { 101 => "Switching", 410 => "Gone" }
  ByCode = {}
  Names.each { |code, message|
    err_name = message.gsub(/[ \-]/, "")
    case code
    when 100...200 then parent = Info
    when 400...500 then parent = Error
    end
    err_class = Class.new(parent)
    err_class.instance_variable_set(:@code, code)
    const_set(err_name, err_class)
    ByCode[code] = err_class
  }
  def self.[](code) = ByCode[code]
end
