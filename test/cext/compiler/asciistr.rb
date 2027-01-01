require_relative "asciistr"
AsciiStr.make.each { |s, name, index| p [s.bytes, name, index] }
