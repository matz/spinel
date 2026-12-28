class FilesUser < FilesLib::Middle
  attr_reader :message

  def initialize(m) = @message = "user #{m}"
end
