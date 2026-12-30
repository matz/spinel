require_relative "cxl_sample"
worker = CxlSample.launch(false)
p worker.class
p worker.join.equal?(worker)
p worker.value
begin
  CxlSample.launch(true).value
rescue ArgumentError => e
  puts e.message
end
p CxlSample.launch(false).value
