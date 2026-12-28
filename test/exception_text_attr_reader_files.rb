# The superclass of an exception class with its own message reader is in a
# required file.
require_relative "exception_text_attr_reader_files/lib"

class Direct < FilesBase
  attr_reader :message

  def initialize(m) = @message = "direct #{m}"
end

module App
  class Failure < FilesLib::Error
    attr_reader :message

    def initialize(m) = @message = "failure #{m}"
  end

  class Rooted < ::FilesBase
    attr_reader :message

    def initialize(m) = @message = "rooted #{m}"
  end
end

class FilesLib::Other < FilesLib::Middle
  attr_reader :message

  def initialize(m) = @message = "other #{m}"
end

module FilesLib
  class Inner < Middle
    attr_reader :message

    def initialize(m) = @message = "inner #{m}"
  end
end

[Direct, App::Failure, App::Rooted, FilesLib::Other, FilesLib::Inner, FilesUser].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message, e.full_message(highlight: false).include?(e.message)
  end
end
