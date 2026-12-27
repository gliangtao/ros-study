from setuptools import find_packages, setup

package_name = 'talker_listener_py'

setup(
    name=package_name,
    version='0.1.0',
    packages=find_packages(exclude=['test']),
    data_files=[
        ('share/ament_index/resource_index/packages',
            ['resource/' + package_name]),
        ('share/' + package_name, ['package.xml']),
        ('share/' + package_name + '/launch', ['launch/talker_listener.launch.py']),
    ],
    install_requires=['setuptools'],
    extras_require={'test': ['pytest']},
    zip_safe=True,
    maintainer='Liangtao Gao',
    maintainer_email='gliangtao@example.com',
    description='Pure-Python talker/listener nodes (ament_python package).',
    license='Apache-2.0',
    entry_points={
        'console_scripts': [
            'talker = talker_listener_py.talker:main',
            'listener = talker_listener_py.listener:main',
        ],
    },
)