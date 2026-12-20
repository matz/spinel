r = loop do
  begin
    break (("a" * 2)..("z" * 2))
  ensure
    begin
      begin
        break (("c" * 2)..("e" * 2))
      ensure
        raise "caught"
      end
    rescue RuntimeError
      10.times { "other" * 20 }
    end
  end
end
p r
