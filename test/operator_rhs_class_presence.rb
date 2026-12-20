class Probe
  begin
    @@missing += (begin
      class Skipped; end
      1
    end)
  rescue NameError
    p :missing
  end
  p defined?(Skipped)

  @@present = 1
  @@present += (begin
    class Created; end
    2
  end)
  p defined?(Created), @@present
end
p defined?(Probe::Skipped), defined?(Probe::Created)
