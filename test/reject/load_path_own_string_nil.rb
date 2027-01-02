# The program's downcase answers nil, for which File.join raises TypeError.
class String
  def downcase = nil
end
load File.join(__dir__, "LOAD_PATH_HIDDEN_LIB".downcase, "a", "zz_hidden.rb")
