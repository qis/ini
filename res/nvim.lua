local dap = require("dap")

local server = "localhost:1234"
local remote = "D:\\Projects\\ini"

dap.adapters.lldb = {
  type = "executable",
  command = ace .. "/bin/lldb-dap",
  enrich_config = function(config, on_config)
    local preset = cmake.get_configure_preset() or ""
    local executable = cmake.get_launch_target_path()
    if preset:find("mingw") and executable then
      local target = remote .. "\\build\\" .. preset .. "\\" .. vim.fn.fnamemodify(executable, ":t")
      config.program = target
      config.console = "internalConsole"
      config.initCommands = {
        "platform select remote-windows",
        "platform connect connect://" .. server,
      }
      config.launchCommands = {
        "target create --remote-file " .. target,
        "process launch --stop-at-entry",
      }
    end
    on_config(config)
    require("dapui").open()
  end,
}
