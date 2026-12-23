# A bare `rescue LoadError` in a body where the program names another class LoadError takes that class: the
# clause stays though the begin makes no call.
module M
  LoadError = NameError
  begin
    MissingConstant
  rescue LoadError
    puts "rescued"
  end
end
