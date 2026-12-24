module M
  1.times { LoadError = NameError }
  begin
    MissingConstant
  rescue LoadError
    puts "rescued"
  end
end

module Other
  1.times { RuntimeError = ArgumentError }
  begin
    raise ArgumentError, "bad"
  rescue RuntimeError
    puts "matched alias"
  end
end
