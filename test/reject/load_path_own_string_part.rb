# The program's downcase answers a word that the path has elsewhere too.
class String
  def downcase = "zz_hidden.rb"
end
load File.join(__dir__, "LOAD_PATH_HIDDEN_LIB".downcase, "a", "zz_hidden.rb")
