# The inner body still belongs to the outer rescue. Only the inner
# rescue can retry the inner body. Each ensure runs on exit.
def nested_retry
  outer = 0
  begin
    outer += 1
    p outer
    raise "outer" if outer == 1
  rescue
    inner = 0
    begin
      inner += 1
      puts "inner"
      retry if inner == 1
    rescue
      retry if inner < 2
    ensure
      puts "inner ensure"
    end
  ensure
    puts "outer ensure"
  end
  p $!
end

nested_retry

attempt = 0
begin
  attempt += 1
  raise if attempt == 1
rescue
  begin
    retry
  ensure
    puts "leaving"
  end
end
p attempt

# A retry in the rescue class expression is already in the inner clause.
def match_retry
  tries = 0
  begin
    raise "outer"
  rescue
    begin
      tries += 1
      p tries
      raise "inner"
    rescue (begin; retry if tries == 1; StandardError; end)
      puts "captured"
    end
  end
end

match_retry
