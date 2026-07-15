"""支持 ``python -m arm_sorter`` 的模块入口。"""

from .main import main

# 将 main 的返回值作为进程退出码，便于批处理脚本判断启动是否失败。
raise SystemExit(main())
