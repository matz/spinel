r = FxKernel.numbered_rows
p r.size, r[1], [1, 2].size
p FxKernel.named_opts[:name], { name: :plain }[:name]
