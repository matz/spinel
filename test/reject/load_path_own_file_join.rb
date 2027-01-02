# CRuby calls the program's File.join, which names another file.
class File
  class << self
    def join(*) = "#{__dir__}/load_path_null_byte.rb"
  end
end
load File.join(__dir__, "load_path_hidden_lib/a/zz_hidden.rb")
