# ros-study

Notebook of my study of ROS2

## Environment

HW: GMKtec EVO-X1 Pro AMD Ryzen™ AI 9 HX 470 AI Mini PC
OS: Ubuntu 26.04.1
ROS: ROS 2 Lyrical Luth
MuJoCo: 3.5.0, Ubuntu 26.04 libmujoco-dev APT package, Python mujoco bindings

## Setup

```sh
setup/install_ros2_sim.sh
setup/install_gpu_rendering.sh
```

## Local CI/CD before PR

```sh
# test your working tree (current checkout)
setup/run_ci_local.sh
# test a pristine clone of HEAD — what CI clones
setup/run_ci_local.sh --clean
# To wipe artifacts in docker
docker run --rm -v "$PWD":/w alpine sh -c 'rm -rf /w/build /w/install /w/log'
```

## Daily study records

"study/" contains sub-folders, one "<DayId>-<Topic>" per day. Each day starts with "plan.md"; when user finishes the day's study, "notes.md" is created/updated with the user's study log, including questions, answers, practices, and other important topics.
